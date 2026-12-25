/**
 * Tencent is pleased to support the open source community by making Tars available.
 *
 * Copyright (C) 2016THL A29 Limited, a Tencent company. All rights reserved.
 *
 * Licensed under the BSD 3-Clause License (the "License"); you may not use this file except 
 * in compliance with the License. You may obtain a copy of the License at
 *
 * https://opensource.org/licenses/BSD-3-Clause
 *
 * Unless required by applicable law or agreed to in writing, software distributed 
 * under the License is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR 
 * CONDITIONS OF ANY KIND, either express or implied. See the License for the 
 * specific language governing permissions and limitations under the License.
 */

#include <algorithm>
#include <cerrno>
#include <exception>
#include <fstream>
#include <memory>
#include <unordered_map>
#include "util/tc_config.h"
#include "util/tc_common.h"
#include "util/tc_encoder.h"

namespace tars
{

TC_ConfigDomain::TC_ConfigDomain(const string &sLine)
{
	_name = TC_Common::trim(sLine);
}

TC_ConfigDomain::~TC_ConfigDomain()
{
	destroy();
}

TC_ConfigDomain::TC_ConfigDomain(const TC_ConfigDomain &tcd)
{
	(*this) = tcd;
}

TC_ConfigDomain& TC_ConfigDomain::operator=(const TC_ConfigDomain &tcd)
{
	if(this != &tcd)
	{
		destroy();

		_name  = tcd._name;
		_param = tcd._param;
		_key   = tcd._key;
		_domain= tcd._domain;
		_line  = tcd._line;

		const map<string, TC_ConfigDomain*> & m = tcd.getDomainMap();
		map<string, TC_ConfigDomain*>::const_iterator it = m.begin();
		while(it != m.end())
		{
			_subdomain[it->first] = it->second->clone();
			++it;
		}
	}
	return *this;
}

TC_ConfigDomain::DomainPath TC_ConfigDomain::parseDomainName(const string& path, bool bWithParam)
{
	TC_ConfigDomain::DomainPath dp;

	if(bWithParam)
	{
		string::size_type pos1 = path.find_first_of(TC_CONFIG_PARAM_BEGIN);
		if(pos1 == string::npos)
		{
			throw TC_Config_Exception("[TC_Config::parseDomainName] : param path '" + path + "' is invalid!" );
		}

		if(path[0] != TC_CONFIG_DOMAIN_SEP)
		{
			throw TC_Config_Exception("[TC_Config::parseDomainName] : param path '" + path + "' must start with '/'!" );
		}

		string::size_type pos2 = path.find_first_of(TC_CONFIG_PARAM_END);
		if(pos2 == string::npos)
		{
			throw TC_Config_Exception("[TC_Config::parseDomainName] : param path '" + path + "' is invalid!" );
		}

		dp._domains = TC_Common::sepstr<string>(path.substr(1, pos1-1), TC_Common::tostr(TC_CONFIG_DOMAIN_SEP));
		dp._param = path.substr(pos1 + 1, pos2 - pos1 - 1);
	}
	else
	{
//    	if(path.length() <= 1 || path[0] != TC_CONFIG_DOMAIN_SEP)
		if(path[0] != TC_CONFIG_DOMAIN_SEP)
		{
			throw TC_Config_Exception("[TC_Config::parseDomainName] : param path '" + path + "' must start with '/'!" );
		}

		dp._domains = TC_Common::sepstr<string>(path.substr(1), TC_Common::tostr(TC_CONFIG_DOMAIN_SEP));
	}

	return dp;
}

TC_ConfigDomain* TC_ConfigDomain::addSubDomain(const string& name)
{
	auto it = _subdomain.lower_bound(name);
	if(it != _subdomain.end() && it->first == name)
	{
		return it->second;
	}

	unique_ptr<TC_ConfigDomain> domain(new TC_ConfigDomain(name));
	it = _subdomain.emplace_hint(it, name, domain.get());
	try
	{
		_domain.push_back(it->first);
	}
	catch(...)
	{
		_subdomain.erase(it);
		throw;
	}
	return domain.release();
}

string TC_ConfigDomain::getParamValue(const string &name) const
{
	map<string, string>::const_iterator it = _param.find(name);
	if( it == _param.end())
	{
		throw TC_ConfigNoParam_Exception("[TC_ConfigDomain::getParamValue] param '" + name + "' not exits!");
	}

	return it->second;
}

TC_ConfigDomain *TC_ConfigDomain::getSubTcConfigDomain(vector<string>::const_iterator itBegin, vector<string>::const_iterator itEnd)
{
	if(itBegin == itEnd)
	{
		return this;
	}

	map<string, TC_ConfigDomain*>::const_iterator it = _subdomain.find(*itBegin);

	//根据匹配规则找不到匹配的子域
	if(it == _subdomain.end())
	{
		return NULL;
	}

	//继续在子域下搜索
	return it->second->getSubTcConfigDomain(itBegin + 1, itEnd);
}

const TC_ConfigDomain *TC_ConfigDomain::getSubTcConfigDomain(vector<string>::const_iterator itBegin, vector<string>::const_iterator itEnd) const
{
	if(itBegin == itEnd)
	{
		return this;
	}

	map<string, TC_ConfigDomain*>::const_iterator it = _subdomain.find(*itBegin);

	//根据匹配规则找不到匹配的子域
	if(it == _subdomain.end())
	{
		return NULL;
	}

	//继续在子域下搜索
	return it->second->getSubTcConfigDomain(itBegin + 1, itEnd);
}

void TC_ConfigDomain::eraseSubTcConfigDomain(vector<string>::iterator itBegin, vector<string>::iterator itEnd)
{
	if(itBegin == itEnd)
	{
		return;
	}

	map<string, TC_ConfigDomain*>::iterator it = _subdomain.find(*itBegin);

	//根据匹配规则找不到匹配的子域
	if (it == _subdomain.end())
	{
		return;
	}
	else
	{
		string domain = *itBegin;

		++itBegin;
		if(itBegin == itEnd)
		{
			//找到了, 删除之
			delete it->second;
			//如果key已经存在,则删除
			for(auto itv = _domain.begin(); itv != _domain.end(); ++itv)
			{
				if (*itv == domain)
				{
					_domain.erase(itv);
					break;
				}
			}
			_subdomain.erase(it);
			return;
		}
		else
		{
			it->second->eraseSubTcConfigDomain(itBegin, itEnd);
		}
	}
}

void TC_ConfigDomain::eraseParamValue(const string &sName)
{
	_param.erase(sName);

	//如果key已经存在,则删除
	for(vector<string>::iterator it = _key.begin(); it != _key.end(); ++it)
	{
		if(*it == sName)
		{
			_key.erase(it);
			break;
		}
	}
}

void TC_ConfigDomain::insertParamValue(const map<string, string> &m)
{
	for(const auto &entry : m)
	{
		insertOrAssignParamValue(entry.first, entry.second);
	}
}

bool TC_ConfigDomain::insertOrAssignParamValue(const string &name, const string &value)
{
	auto it = _param.lower_bound(name);
	if(it != _param.end() && it->first == name)
	{
		it->second = value;
		return false;
	}

	it = _param.emplace_hint(it, name, value);
	try
	{
		_key.push_back(it->first);
	}
	catch(...)
	{
		_param.erase(it);
		throw;
	}
	return true;
}

void TC_ConfigDomain::setParamValue(const string &name, const string &value)
{
	if(!insertOrAssignParamValue(name, value))
	{
		// Repeated keys follow the order of their last occurrence.
		auto it = std::find(_key.begin(), _key.end(), name);
		if(it != _key.end())
		{
			std::rotate(it, it + 1, _key.end());
		}
	}
}

void TC_ConfigDomain::setParamValue(const string &line)
{
	if(line.empty())
	{
		return;
	}

	_line.push_back(line);

	string::size_type pos = 0;
	for(; pos <= line.length() - 1; pos++)
	{
		if (line[pos] == '=')
		{
			if(pos > 0 && line[pos-1] == '\\')
			{
				continue;
			}

			string name  = parse(TC_Common::trim(line.substr(0, pos), " \r\n\t"));

			string value;
			if(pos < line.length() - 1)
			{
				value = parse(TC_Common::trim(line.substr(pos + 1), " \r\n\t"));
			}

			setParamValue(name, value);
			return;
		}
	}

	// also need parse
	string name = parse(TC_Common::trim(line, " \r\n\t"));
	setParamValue(name, "");
}

string TC_ConfigDomain::parse(const string& s)
{
	if(s.empty())
	{
		return "";
	}

	string param;
	string::size_type pos = 0;
	for(; pos <= s.length() - 1; pos++)
	{
		char c;
		if(s[pos] == '\\' && pos < s.length() - 1)
		{
			switch (s[pos+1])
			{
			case '\\':
				c = '\\';
				pos++;
				break;
			case 'r':
				c = '\r';
				pos++;
				break;
			case 'n':
				c = '\n';
				pos++;
				break;
			case 't':
				c = '\t';
				pos++;
				break;
			case '=':
				c = '=';
				pos++;
				break;
			default:
				throw TC_Config_Exception("[TC_ConfigDomain::parse] '" + s + "' is invalid, '" + TC_Common::tostr(s[pos]) + TC_Common::tostr(s[pos+1]) + "' couldn't be parse!" );
			}

			param += c;
		}
		else if (s[pos] == '\\')
		{
			throw TC_Config_Exception("[TC_ConfigDomain::parse] '" + s + "' is invalid, '" + TC_Common::tostr(s[pos]) + "' couldn't be parse!" );
		}
		else
		{
			param += s[pos];
		}
	}

	return param;
}

namespace
{

[[noreturn]] void rejectInvalidEscape(const string &s)
{
	throw TC_Config_Exception("[TC_ConfigDomain::reverse_parse] '" + s + "' is invalid, couldn't be parse!");
}

void validateEscaped(const string &s)
{
	if(s.find_first_of("<>") != string::npos)
	{
		rejectInvalidEscape(s);
	}
}

void appendEscaped(string &buffer, const string &s)
{
	size_t start = 0;
	for(size_t pos = 0; pos < s.size(); ++pos)
	{
		char escaped;
		switch(s[pos])
		{
		case '\\':
		case '=':
			escaped = s[pos];
			break;
		case '\r':
			escaped = 'r';
			break;
		case '\n':
			escaped = 'n';
			break;
		case '\t':
			escaped = 't';
			break;
		case '<':
		case '>':
			rejectInvalidEscape(s);
		default:
			continue;
		}

		buffer.append(s, start, pos - start);
		buffer.push_back('\\');
		buffer.push_back(escaped);
		start = pos + 1;
	}
	buffer.append(s, start, s.size() - start);
}

string trimSpaces(const string &s)
{
	const auto start = s.find_first_not_of(' ');
	return start == string::npos ? string() : s.substr(start, s.find_last_not_of(' ') - start + 1);
}

}

string TC_ConfigDomain::reverse_parse(const string &s)
{
	string buffer;
	appendEscaped(buffer, s);
	return buffer;
}

string TC_ConfigDomain::getName() const
{
	return _name;
}

void TC_ConfigDomain::setName(const string& name)
{
	_name = name;
}

vector<string> TC_ConfigDomain::getKey() const
{
	return _key;
}

vector<string> TC_ConfigDomain::getLine() const
{
	return _line;
}

vector<string> TC_ConfigDomain::getSubDomain() const
{
	return _domain;
}

void TC_ConfigDomain::destroy()
{
	_param.clear();
	_key.clear();
	_line.clear();
	_domain.clear();

	map<string, TC_ConfigDomain*>::iterator it = _subdomain.begin();
	while(it != _subdomain.end())
	{
		delete it->second;
		++it;
	}

	_subdomain.clear();
}

string TC_ConfigDomain::tostr(int depth) const
{
	string buffer;
	appendTo(buffer, depth);
	return buffer;
}

void TC_ConfigDomain::appendTo(string &buffer, int depth) const
{
	const size_t indent = depth > 0 ? static_cast<size_t>(depth) * 2 : 0;
	buffer.append(indent, ' ');
	buffer.push_back('<');
	appendEscaped(buffer, _name);
	buffer += ">\n";

	for(const auto &key : _key)
	{
		const auto it = _param.find(key);
		assert(it != _param.end());

		buffer.append(indent + 2, ' ');
		appendEscaped(buffer, key);
		if(!it->second.empty())
		{
			buffer.push_back('=');
			appendEscaped(buffer, it->second);
		}
		buffer.push_back('\n');
	}

	for(const auto &name : _domain)
	{
		const auto it = _subdomain.find(name);
		assert(it != _subdomain.end());
		it->second->appendTo(buffer, depth + 1);
	}

	buffer.append(indent, ' ');
	buffer += "</";
	appendEscaped(buffer, _name);
	buffer += ">\n";
}

void TC_ConfigDomain::mergeParamsInto(TC_ConfigDomain *destination) const
{
	if(destination)
	{
		destination->_key.reserve(destination->_key.size() + _key.size());
		destination->_line.reserve(destination->_line.size() + _key.size());
	}
	unordered_map<string, size_t> lastOccurrence;

	for(const auto &sourceKey : _key)
	{
		const auto param = _param.find(sourceKey);
		assert(param != _param.end());
		const auto &sourceValue = param->second;

		// Rebuild the line recorded by parse(). Other whitespace is escaped.
		string line;
		line.reserve(sourceKey.size() + (sourceValue.empty() ? 0 : sourceValue.size() + 1));
		appendEscaped(line, sourceKey);
		if(!sourceValue.empty())
		{
			line.push_back('=');
			appendEscaped(line, sourceValue);
		}
		const auto start = line.find_first_not_of(' ');
		if(start == string::npos || line[start] == '#')
		{
			continue;
		}
		if(!destination)
		{
			throw TC_Config_Exception("[TC_Config::parse]:parse error : hasn't match");
		}
		line.resize(line.find_last_not_of(' ') + 1);
		line.erase(0, start);
		destination->_line.push_back(std::move(line));

		string key = trimSpaces(sourceKey);
		string value;
		if(!sourceValue.empty() && !sourceKey.empty() && sourceKey.back() == '\\')
		{
			// The parser treats '=' immediately after a backslash as part of the key.
			key.push_back('=');
			const auto end = sourceValue.find_last_not_of(' ');
			if(end != string::npos)
			{
				key.append(sourceValue, 0, end + 1);
			}
		}
		else
		{
			value = trimSpaces(sourceValue);
		}

		const auto it = destination->_param.lower_bound(key);
		if(it != destination->_param.end() && it->first == key)
		{
			it->second = std::move(value);
			lastOccurrence[key] = destination->_key.size();
		}
		else
		{
			destination->_param.emplace_hint(it, key, std::move(value));
		}
		destination->_key.push_back(std::move(key));
	}

	// Remove earlier occurrences in one pass, including keys that collide after trimming.
	if(!lastOccurrence.empty())
	{
		auto &keys = destination->_key;
		size_t next = 0;
		for(size_t i = 0; i < keys.size(); ++i)
		{
			const auto it = lastOccurrence.find(keys[i]);
			if(it == lastOccurrence.end() || it->second == i)
			{
				if(next != i)
				{
					keys[next] = std::move(keys[i]);
				}
				++next;
			}
		}
		keys.resize(next);
	}
}

void TC_ConfigDomain::closeDomain(vector<TC_ConfigDomain*> &domains, const string &name)
{
	if(domains.empty())
	{
		throw TC_Config_Exception("[TC_Config::parse]:parse error! <" + name + "> hasn't matched domain.");
	}
	const auto &openName = domains.back()->_name;
	if(openName != name)
	{
		throw TC_Config_Exception("[TC_Config::parse]:parse error! <" + openName + "> hasn't match <" + name + ">.");
	}
	domains.pop_back();
}

void TC_ConfigDomain::mergeSubDomainInto(vector<TC_ConfigDomain*> &domains) const
{
	const auto name = reverse_parse(_name);
	if(!name.empty() && name.front() == '/')
	{
		// The serialized start tag of a slash-prefixed name acts as a closing tag.
		closeDomain(domains, name.substr(1));
	}
	else
	{
		if(domains.empty())
		{
			throw TC_Config_Exception("[TC_Config::parse]:parse error : hasn't match");
		}
		domains.push_back(domains.back()->addSubDomain(name));
	}

	mergeParamsInto(domains.empty() ? nullptr : domains.back());
	for(const auto &childName : _domain)
	{
		const auto child = _subdomain.find(childName);
		assert(child != _subdomain.end());
		child->second->mergeSubDomainInto(domains);
	}
	closeDomain(domains, name);
}

void TC_ConfigDomain::validateSerializable() const
{
	validateEscaped(_name);
	for(const auto &key : _key)
	{
		const auto param = _param.find(key);
		assert(param != _param.end());
		validateEscaped(key);
		validateEscaped(param->second);
	}
	for(const auto &childName : _domain)
	{
		const auto child = _subdomain.find(childName);
		assert(child != _subdomain.end());
		child->second->validateSerializable();
	}
}

/********************************************************************/
/*		TC_Config implement										    */
/********************************************************************/

TC_Config::TC_Config() : _root("")
{
}

TC_Config::TC_Config(const TC_Config &tc)
		: _root(tc._root)
{

}

TC_Config& TC_Config::operator=(const TC_Config &tc)
{
	if(this != &tc)
	{
		_root = tc._root;
	}

	return *this;
}

void TC_Config::parse(istream &is)
{
	_root.destroy();

	vector<TC_ConfigDomain*> domains{&_root};

	string line;
	while(getline(is, line))
	{
		line = TC_Common::trim(line, " \r\n\t");

		if(line.length() == 0)
		{
			continue;
		}

		if(line[0] == '#')
		{
			continue;
		}
		else if(line[0] == '<')
		{
			string::size_type posl = line.find_first_of('>');

			if(posl == string::npos)
			{
				throw TC_Config_Exception("[TC_Config::parse]:parse error! line : " + line);
			}

			if(line[1] == '/')
			{
				TC_ConfigDomain::closeDomain(domains, line.substr(2, posl - 2));
			}
			else
			{
				string name(line.substr(1, posl - 1));

				domains.push_back(domains.back()->addSubDomain(name));
			}
		}
		else
		{
			domains.back()->setParamValue(line);
		}
	}

	if(domains.size() != 1)
	{
		throw TC_Config_Exception("[TC_Config::parse]:parse error : hasn't match");
	}
}

void TC_Config::parseFile(const string &sFileName)
{
	if(sFileName.length() == 0)
	{
		throw TC_Config_Exception("[TC_Config::parseFile]:file name is empty");
	}

	ifstream ff;
#if TARGET_PLATFORM_WINDOWS
    std::wstring wideFileName;
    if (!TC_Encoder::utf8ToWide(sFileName, wideFileName))
    {
        THROW_EXCEPTION_SYSCODE(TC_Config_Exception, "[TC_Config::parseFile]:invalid UTF-8 file name: " + sFileName);
    }
	ff.open(wideFileName.c_str());
#else
	ff.open(sFileName.c_str());
#endif
	if (!ff)
	{
		THROW_EXCEPTION_SYSCODE(TC_Config_Exception, "[TC_Config::parseFile]:fopen fail: " + sFileName);
		// throw TC_Config_Exception("[TC_Config::parseFile]:fopen fail: " + sFileName, TC_Exception::getSystemCode());
	}

	parse(ff);
}

void TC_Config::parseString(const string& buffer)
{
	istringstream iss;
	iss.str(buffer);

	parse(iss);
}

string TC_Config::operator[](const string &path) const
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(path, true);

	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		throw TC_ConfigNoParam_Exception("[TC_Config::operator[]] path '" + path + "' not exits!");
	}

	return pTcConfigDomain->getParamValue(dp._param);
}

string TC_Config::get(const string &sName, const string &sDefault) const
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(sName, true);
	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		return sDefault;
	}

	const auto &params = pTcConfigDomain->getParamMap();
	const auto it = params.find(dp._param);
	return it == params.end() ? sDefault : it->second;
}

void TC_Config::set(const string &sName, const string &value)
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(sName, true);

	TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		pTcConfigDomain = &_root;

		for(size_t i = 0; i < dp._domains.size(); i++)
		{
			pTcConfigDomain = pTcConfigDomain->addSubDomain(dp._domains[i]);
		}
	}

	pTcConfigDomain->insertOrAssignParamValue(dp._param, value);
}

void TC_Config::erase(const string &sName)
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(sName, true);

	TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain != NULL)
	{
		pTcConfigDomain->eraseParamValue(dp._param);
	}
}

void TC_Config::eraseDomain(const string &sName)
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(sName, false);

	_root.eraseSubTcConfigDomain(dp._domains.begin(), dp._domains.end());
}

bool TC_Config::getDomainMap(const string &path, map<string, string> &m) const
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(path, false);

	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		return false;
	}

	m = pTcConfigDomain->getParamMap();

	return true;
}

map<string, string> TC_Config::getDomainMap(const string &path) const
{
	map<string, string> m;

	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(path, false);

	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain != NULL)
	{
		m = pTcConfigDomain->getParamMap();
	}

	return m;
}

vector<string> TC_Config::getDomainKey(const string &path) const
{
	vector<string> v;

	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(path, false);

	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain != NULL)
	{
		v = pTcConfigDomain->getKey();
	}

	return v;
}

vector<string> TC_Config::getDomainLine(const string &path) const
{
	vector<string> v;

	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(path, false);

	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain != NULL)
	{
		v = pTcConfigDomain->getLine();
	}

	return v;
}

bool TC_Config::hasDomainVector(const string &path) const
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(path, false);

	//根域, 特殊处理
	if(dp._domains.empty())
	{
		return !_root.getSubDomain().empty();
	}

	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		return false;
	}

	return true;
}

bool TC_Config::getDomainVector(const string &path, vector<string> &vtDomains) const
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(path, false);

	//根域, 特殊处理
	if(dp._domains.empty())
	{
		vtDomains = _root.getSubDomain();
		return !vtDomains.empty();
	}

	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		return false;
	}

	vtDomains = pTcConfigDomain->getSubDomain();

	return true;
}

vector<string> TC_Config::getDomainVector(const string &path) const
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(path, false);

	//根域, 特殊处理
	if(dp._domains.empty())
	{
		return _root.getSubDomain();
	}

	const TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		return vector<string>();
	}

	return pTcConfigDomain->getSubDomain();
}

TC_ConfigDomain *TC_Config::newTcConfigDomain(const string &sName)
{
	return new TC_ConfigDomain(sName);
}

TC_ConfigDomain *TC_Config::searchTcConfigDomain(const vector<string>& domains)
{
	return _root.getSubTcConfigDomain(domains.begin(), domains.end());
}

const TC_ConfigDomain *TC_Config::searchTcConfigDomain(const vector<string>& domains) const
{
	return _root.getSubTcConfigDomain(domains.begin(), domains.end());
}

int TC_Config::insertDomain(const string &sCurDomain, const string &sAddDomain, bool bCreate)
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(sCurDomain, false);

	TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		if(bCreate)
		{
			pTcConfigDomain = &_root;

			for(size_t i = 0; i < dp._domains.size(); i++)
			{
				pTcConfigDomain = pTcConfigDomain->addSubDomain(dp._domains[i]);
			}
		}
		else
		{
			return -1;
		}
	}

	pTcConfigDomain->addSubDomain(sAddDomain);

	return 0;
}

int TC_Config::insertDomainParam(const string &sCurDomain, const map<string, string> &m, bool bCreate)
{
	TC_ConfigDomain::DomainPath dp = TC_ConfigDomain::parseDomainName(sCurDomain, false);

	TC_ConfigDomain *pTcConfigDomain = searchTcConfigDomain(dp._domains);

	if(pTcConfigDomain == NULL)
	{
		if(bCreate)
		{
			pTcConfigDomain = &_root;

			for(size_t i = 0; i < dp._domains.size(); i++)
			{
				pTcConfigDomain = pTcConfigDomain->addSubDomain(dp._domains[i]);
			}
		}
		else
		{
			return -1;
		}
	}

	pTcConfigDomain->insertParamValue(m);

	return 0;
}

string TC_Config::tostr() const
{
	string buffer;
	appendTo(buffer);
	return buffer;
}

void TC_Config::appendTo(string &buffer) const
{
	for(const auto &entry : _root.getDomainMap())
	{
		entry.second->appendTo(buffer, 0);
	}
}

void TC_Config::joinConfig(const TC_Config &cf, bool bUpdate)
{
	const auto &first = bUpdate ? *this : cf;
	const auto &second = bUpdate ? cf : *this;
	TC_ConfigDomain merged("");
	merged._name = _root._name;
	vector<TC_ConfigDomain*> domains{&merged};
	std::exception_ptr parseError;
	try
	{
		for(const auto *source : {&first, &second})
		{
			for(const auto &entry : source->_root._subdomain)
			{
				entry.second->mergeSubDomainInto(domains);
			}
		}
		if(domains.size() != 1)
		{
			throw TC_Config_Exception("[TC_Config::parse]:parse error : hasn't match");
		}
	}
	catch(const TC_Config_Exception &)
	{
		// Serialization errors in either source used to take precedence over parse errors.
		// Validate both trees before publishing a partially merged result.
		for(const auto *source : {&first, &second})
		{
			for(const auto &entry : source->_root._subdomain)
			{
				entry.second->validateSerializable();
			}
		}
		parseError = std::current_exception();
	}

	_root._param.swap(merged._param);
	_root._key.swap(merged._key);
	_root._subdomain.swap(merged._subdomain);
	_root._domain.swap(merged._domain);
	_root._line.swap(merged._line);
	if(parseError)
	{
		std::rethrow_exception(parseError);
	}
}

}
