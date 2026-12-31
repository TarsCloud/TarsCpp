#include "util/tc_http.h"
#include "util/tc_port.h"
#include "util/tc_common.h"
#include "util/tc_clientsocket.h"
#include "util/tc_network_buffer.h"
#include "util/tc_openssl.h"
#include <string.h>

namespace tars
{
unordered_map<string, int> TC_Http::HEADER = {
		{"GET", TC_HttpRequest::REQUEST_GET},
		{"POST", TC_HttpRequest::REQUEST_POST},
		{"PUT", TC_HttpRequest::REQUEST_PUT},
		{"PATCH", TC_HttpRequest::REQUEST_PATCH},
		{"OPTIONS", TC_HttpRequest::REQUEST_OPTIONS},
		{"PRI", TC_HttpRequest::REQUEST_PRI},
		{"DELETE", TC_HttpRequest::REQUEST_DELETE},
		{"HEAD", TC_HttpRequest::REQUEST_HEAD},
};

unordered_map<int, string> TC_Http::HEADER_REVERSE = {
		{TC_HttpRequest::REQUEST_GET, "GET"},
		{TC_HttpRequest::REQUEST_POST, "POST"},
		{TC_HttpRequest::REQUEST_PUT, "PUT"},
		{TC_HttpRequest::REQUEST_PATCH, "PATCH"},
		{TC_HttpRequest::REQUEST_OPTIONS, "OPTIONS"},
		{TC_HttpRequest::REQUEST_PRI, "PRI"},
		{TC_HttpRequest::REQUEST_DELETE, "DELETE"},
		{TC_HttpRequest::REQUEST_HEAD, "HEAD"},
};


bool TC_Http::CmpCase::operator()(const string &s1, const string &s2) const
{
	if (TC_Port::strcasecmp(s1.c_str(), s2.c_str()) < 0)
	{
		return true;
	}
	else
	{
		return false;
	}
}

bool TC_URL::isValid() const
{
	return !_sURL.empty();
}

string TC_URL::getURL() const
{
	return _sURL;
}

string TC_URL::type2String() const
{
	switch (_iURLType)
	{
	case HTTP:
		return "http";
	case HTTPS:
		return "https";
	case FTP:
		return "ftp";
	}

	return "http";
}

string TC_URL::getDefaultPort() const
{
	switch (_iURLType)
	{
	case HTTP:
		return "80";
	case HTTPS:
		return "443";
	case FTP:
		return "21";
	}

	return "80";
}

bool TC_URL::isDefaultPort() const
{
	return _sPort == getDefaultPort();
}

string TC_URL::toURL()
{
	_sURL.clear();

	_sURL = _sScheme;
	_sURL += "://";

	if (!_sUser.empty())
		_sURL += _sUser;

	if (!_sUser.empty() && !_sPass.empty())
	{
		_sURL += ":";
		_sURL += _sPass;
	}

	if (!_sUser.empty())
		_sURL += "@";

	_sURL += _sDomain;

	if (!isDefaultPort())
	{
		_sURL += ":";
		_sURL += _sPort;
	}

	_sURL += getRequest();

	return _sURL;
}

string TC_URL::getRequest() const
{
	string sURL;

	if (!_sPath.empty())
		sURL += _sPath;

	if (!_sQuery.empty())
		sURL += "?" + _sQuery;

	if (!_sRef.empty())
		sURL += "#" + _sRef;

	return sURL;
}

bool TC_URL::parseURL(const string &originRequest)
{
	if (originRequest.empty())
	{
		return false;
	}

	clear();

	int iPos = 0;

	if (TC_Port::strncasecmp(originRequest.c_str(), "http://" , 7) == 0)
	{
		//http开头
		_iURLType  = HTTP;
		iPos = 7;
		_sScheme = "http";
	}
	else if (TC_Port::strncasecmp(originRequest.c_str(), "https://" , 8) == 0)
	{
		//https开头
		_iURLType  = HTTPS;
		iPos = 8;
		_sScheme = "https";
	}
	else if (TC_Port::strncasecmp(originRequest.c_str(), "ftp://", 6) == 0)
	{
		//ftps开头
		_iURLType  = FTP;
		iPos = 6;
		_sScheme = "ftp";
	}
	else
	{
		//默认用http
		_iURLType  = HTTP;
		iPos = 0;
		_sScheme = "http";
	}

	string::size_type index            = originRequest.find("/", iPos);
	string::size_type nQuestionIndex   = originRequest.find("?", iPos);
	string::size_type nNumbersignIndex = originRequest.find("#", iPos);

	string  sUrlAuthority;
	string  sUrlPath;

	if (nQuestionIndex < index)
	{
		sUrlAuthority = originRequest.substr(iPos, nQuestionIndex - iPos);

		sUrlPath += '/';
		sUrlPath += originRequest.substr(nQuestionIndex);
	}
	else if (nNumbersignIndex < index)
	{
		sUrlAuthority = originRequest.substr(iPos, nNumbersignIndex - iPos);

		sUrlPath += '/';
		sUrlPath += originRequest.substr(nNumbersignIndex);
	}
	else
	{
		if (index == string::npos)
		{
			sUrlAuthority = originRequest.substr(iPos, index);
			sUrlPath = "";
		}
		else
		{
			sUrlAuthority = originRequest.substr(iPos, index - iPos);
			sUrlPath = originRequest.substr(index);
		}
	}

	//////解析Authority
	index = sUrlAuthority.find("@");
	if (index != string::npos)
	{
		_sUser = sUrlAuthority.substr(0, index);
		_sDomain = sUrlAuthority.substr(index + 1);
	}
	else
	{
		_sDomain    = sUrlAuthority;
	}

	//////解析User:Pass
	index = _sUser.find(":");
	if (index != string::npos)
	{
		_sPass = _sUser.substr(index + 1);
		_sUser = _sUser.substr(0, index);
	}

	//////解析Host:Port
	index = _sDomain.find(":");
	if (index != string::npos)
	{
		_sPort = _sDomain.substr(index + 1);

		_sDomain = _sDomain.substr(0, index);
	}
	else
	{
		_sPort      = getDefaultPort();
	}

	//////解析Path Query Ref
	index = sUrlPath.find("?");
	if (index != string::npos)
	{
		_sPath = sUrlPath.substr(0, index);
		_sQuery = sUrlPath.substr(index + 1);

		index = _sQuery.rfind("#");
		if (index != string::npos)
		{
			_sRef = _sQuery.substr(index + 1);
			_sQuery = _sQuery.substr(0, index);
		}
	}
	else
	{
		_sPath      = sUrlPath;
		_sQuery     = "";

		index = _sPath.rfind("#");
		if (index != string::npos)
		{
			_sRef = _sPath.substr(index + 1);
			_sPath = _sPath.substr(0, index);
		}
	}

	if (_sPath.empty())
	{
		_sPath = "/";
	}

	toURL();

	if(_sPort == "0")
	{
		//unix local套接字模式
		_sDomain = TC_Common::replace(_sDomain, "$", FILE_SEP);
		return true;
	}

	//域名或者IP必须包含一个点
	if (_sDomain.find(".") == string::npos)
	{
		return false;
	}

	return true;
}

void TC_URL::specialize()
{
	//规整化路径
	/*string sUrlPath = simplePath(getPath());

	_fragment["path"]   = sUrlPath;*/
	_sPath = simplePath(getPath());

	_sURL = toURL();
}

void TC_URL::clear()
{
	_sScheme = "";
	_sUser = "";
	_sPass = "";
	_sDomain = "";
	_sPort = "";
	_sPath = "";
	_sQuery = "";
	_sRef = "";

	_sURL.clear();
}

string TC_URL::getScheme() const
{
	return _sScheme;
}

string TC_URL::getUserName() const
{
	return _sUser;
}

string TC_URL::getPassword() const
{
	return _sPass;
}

string TC_URL::getDomain() const
{
	return _sDomain;
}

string TC_URL::getPort() const
{
	return _sPort;
}

string TC_URL::getPath() const
{
	return _sPath;
}

string TC_URL::getQuery() const
{
	return _sQuery;
}

string TC_URL::getRef() const
{
	return _sRef;
}

string TC_URL::getRelativePath() const
{
	string sURL = getPath();

	string::size_type pos;


	pos   = sURL.rfind("/");

	if (pos == string::npos)
	{
		return "/";
	}
	else
	{
		return sURL.substr(0, pos + 1);
	}
}

string TC_URL::getRootPath() const
{
	string sURL = _sScheme;
	sURL += "://";

	if (!_sUser.empty())
		sURL += _sUser;

	if (!_sUser.empty() && !_sPass.empty())
	{
		sURL += ":";
		sURL += _sPass;
	}

	if (!_sUser.empty())
		sURL += "@";

	sURL += _sDomain;

	if (!isDefaultPort())
	{
		sURL += ":";
		sURL += _sPort;
	}

	sURL += "/";

	return sURL;
}

TC_URL TC_URL::buildWithRelativePath(const string &sRelativePath) const
{
	string sURL;

	if (!sRelativePath.empty() && sRelativePath[0] == '/')
	{
		//如果链接是用"/"开头的相对地址，那么应该用Host+相对地址
		sURL = sRelativePath.substr(1);
	}
	else if (sRelativePath[0] == '#')
	{
		//#
		sURL = getPath().substr(1);

		if (!getQuery().empty())
			sURL += "?" + getQuery();

		sURL += sRelativePath;

	}
	else
	{
		//相对地址
		sURL = getRelativePath().substr(1) + sRelativePath;
	}

	sURL = getRootPath() + simplePath("/" + sURL).substr(1);

	TC_URL url;

	url.parseURL(sURL);

	return url;
}

string TC_URL::simplePath(const string &sPath) const
{
	//所有./都去掉
	size_t pos      = 0;
	string sNewPath = sPath;

	while (true)
	{
		size_t dotPos = sNewPath.find("./", pos);

		if (dotPos != string::npos)
		{
			if ((dotPos == 0) || (sNewPath.at(dotPos - 1) == '/'))
			{
				sNewPath.erase(dotPos, 2);
			}
			else
			{
				pos = dotPos + 2;
			}
		}
		else
		{
			break;
		}
	}

	//如果路径是以.结尾的, 则.去掉
	if (((sNewPath.length() >= 2) && (sNewPath.substr(sNewPath.length() - 2) == "/.")) || (sNewPath == "."))
	{
		sNewPath.erase(sNewPath.length() - 1);
	}

	//处理/../的形式
	pos = 0;
	size_t startPos = 0;

	while (1)
	{
		size_t slashDot = sNewPath.find("/../", pos);

		if (slashDot != string::npos)
		{
			if (0 == slashDot)
			{
				sNewPath.erase(0, 3);
				continue;
			}

			if ( (slashDot > 1) && (sNewPath.substr(slashDot - 2, 2) == "..") )
			{
				pos = slashDot + 4;
				continue;
			}

			startPos = sNewPath.rfind('/', slashDot - 1);

			if (startPos == string::npos) startPos = 0;

			sNewPath.erase(startPos, slashDot + 4 - startPos - 1);
		}
		else
		{
			break;
		}
	}

	//处理/..结尾的情况
	if ((sNewPath.size() >= 3) && (sNewPath.substr(sNewPath.size() - 3, 3) == "/.."))
	{
		size_t slashDot = sNewPath.size() - 3;
		if (!((slashDot > 1) && (sNewPath.substr(slashDot - 2, 2) == "..")))
		{
			startPos = sNewPath.rfind ('/', slashDot - 1);
			if (startPos == string::npos) startPos = 0;
			sNewPath.erase (startPos + 1);
		}
	}

	return sNewPath;
}

////////////////////////////////////////////////////////////////////

void TC_Http::setHeader(const string &sHeadName, const string &sHeadValue)
{
	//Set-Cookie和Cookie可以有多个头
	const char * pStr1 = "SET-COOKIE";
	const char * pStr2 = "COOKIE";//原则上COOKIE只有一个，担心有兼容性问题，保留
	if ((TC_Port::strcasecmp(sHeadName.c_str(), pStr1) != 0) && (TC_Port::strcasecmp(sHeadName.c_str(), pStr2) != 0))
	{
		_headers.erase(sHeadName);
	}

	_headers.insert(multimap<string, string>::value_type(sHeadName, sHeadValue));
}

bool TC_Http::hasHeader(const char *sHeader) const
{
	http_header_type::const_iterator it = _headers.find(sHeader);
	if (it == _headers.end())
	{
		return false;
	}

	return true;
}

bool TC_Http::checkHeader(const char *sHeader, const char *value) const
{
	http_header_type::const_iterator it = _headers.find(sHeader);
	if (it == _headers.end())
	{
		return false;
	}

	return TC_Port::strcasecmp(it->second.c_str(), value) == 0;
}

string TC_Http::getHeader(const string& sHeader) const
{
	http_header_type::const_iterator it = _headers.find(sHeader);
	if (it == _headers.end())
	{
		return "";
	}

	return it->second;
}

string TC_Http::getContentType() const
{
	return getHeader("Content-Type");
}

string TC_Http::getHost() const
{
	return getHeader("Host");
}

size_t TC_Http::getContentLength() const
{
	string s = getHeader("Content-Length");
	if (s.empty())
	{
		return 0;
	}

	return TC_Common::strto<size_t>(s);
}

string TC_Http::genHeader() const
{
	string sHttpHeader;

	for (http_header_type::const_iterator it = _headers.begin(); it != _headers.end(); ++it)
	{
		if (it->second != "")
		{
			sHttpHeader += it->first;
			sHttpHeader += ": ";
			sHttpHeader += it->second;
			sHttpHeader += "\r\n";
		}
	}

	return sHttpHeader;
}

void TC_Http::genHeader(string &sHttpHeader) const
{
	for (http_header_type::const_iterator it = _headers.begin(); it != _headers.end(); ++it)
	{
		if (it->second != "")
		{
			sHttpHeader += it->first;
			sHttpHeader += ": ";
			sHttpHeader += it->second;
			sHttpHeader += "\r\n";
		}
	}
}

vector<string> TC_Http::getHeaderMulti(const string &sHeadName) const
{
	vector<string> v;

	http_header_type::const_iterator itEnd = _headers.end();

	for ( http_header_type::const_iterator it = _headers.begin(); it != itEnd; ++it)
	{
		if (TC_Port::strcasecmp(it->first.c_str(), sHeadName.c_str()) == 0)
		{
			v.push_back(it->second);
		}
	}

	return v;
}

void TC_Http::reset()
{
	_headers.clear();
	_version.clear();
	_headLength = 0;
	_content.clear();
	_bIsChunked = false;
	_headComplete = false;
}

void TC_Http::getHeaders(map<string, string> &header) const
{
	for(auto it = _headers.begin(); it != _headers.end(); ++it)
	{
		header.insert(map<string, string>::value_type(it->first, it->second));
	}
}

/********************* TC_HttpCookie ***********************/

bool TC_HttpCookie::matchDomain(const string &sCookieDomain, const string &sDomain)
{
	string sCookieDomainNew = TC_Common::lower(sCookieDomain);

	//没有点的自动加点
	if (sCookieDomainNew.find(".") != 0)
	{
		sCookieDomainNew = "." + sCookieDomainNew;
	}

	string::size_type pos = sCookieDomainNew.find(".");

	//sCookieDomain串至少有两个点
	if (pos == string::npos || (pos == 0 && sCookieDomainNew.rfind(".") == 0))
	{
		return false;
	}

	string sLowerDomain = TC_Common::lower(sDomain);

	//后边是子域名
	if (sDomain.length() >= sCookieDomainNew.length() &&
		sLowerDomain.compare(sDomain.length() - sCookieDomainNew.length(), sCookieDomainNew.length(), sCookieDomainNew) == 0)
	{
		return true;
	}

	//去掉.相等
	if (sLowerDomain == sCookieDomainNew.substr(1))
	{
		return true;
	}

	return false;
}

size_t TC_HttpCookie::matchPath(const string &sCookiePath, const string &sPath)
{
	if (sCookiePath.empty() || sPath.empty()) return 0;

	//都在最后加/再匹配
	string sCookiePath1 = (sCookiePath.at(sCookiePath.length() - 1) == '/') ? sCookiePath : sCookiePath + "/";

	string sPath1 = (sPath.at(sPath.length() - 1) == '/') ? sPath : sPath + "/";

	if (sPath1.find(sCookiePath1) == 0)
	{
		return sCookiePath1.length();
	}

	return 0;
}

void TC_HttpCookie::clear()
{
	_cookies.clear();
}

bool TC_HttpCookie::fixDomain(const string &sDomain, string &sFixDomain)
{
	if (sDomain.empty())
	{
		return false;
	}

	sFixDomain = sDomain;

	//自动加.
	if (sDomain.at(0) != '.')
	{
		sFixDomain = "." + sDomain;
	}

	//domain至少两段
	if (sFixDomain.find(".") == sFixDomain.rfind("."))
		return false;

	return true;
}

void TC_HttpCookie::addCookie(const Cookie &cookie, list<Cookie> &cookies)
{
	string sDomain;

	Cookie cookieNew = cookie;

	if (!fixDomain(cookieNew._domain, sDomain))
		return;

	cookieNew._domain = sDomain;

	if (cookieNew._path.empty())
		return;

	list<Cookie>::iterator it = cookies.begin();

	string sName;
	if (cookieNew._data.size() >= 1)
	{
		sName = cookieNew._data.begin()->first;
	}

	while (it != cookies.end())
	{
		//检查Cookie是否过期
		if (isCookieExpires(*it))
		{
			cookies.erase(it++);
		}
		else if (TC_Port::strcasecmp(it->_domain.c_str(), cookieNew._domain.c_str()) == 0
				 && strcmp(it->_path.c_str(), cookieNew._path.c_str()) == 0
				 && it->_isSecure == cookieNew._isSecure)
		{
			if (it->_expires == cookieNew._expires)
			{
				//domain/path/expires都匹配的情况下, 覆盖老cookie的数据
				cookieNew._data.insert(it->_data.begin(), it->_data.end());

				cookies.erase(it++);
			}
			else
			{
				//超时间不一样,但存在同样的key，需删除
				if (it->_data.find(sName) != it->_data.end())
				{
					it->_data.erase(sName);
				}
				++it;
			}
		}
		else
		{
			++it;
		}
	}

	cookies.push_back(cookieNew);
}

void TC_HttpCookie::addCookie(const Cookie &cookie)
{
	addCookie(cookie, _cookies);
}

void TC_HttpCookie::addCookie(const list<Cookie> &cookie)
{
	list<Cookie>::const_iterator it = cookie.begin();

	while (it != cookie.end())
	{
		addCookie(*it);

		++it;
	}
}

void TC_HttpCookie::addCookie(const string &sRspURL, const vector<string> &vCookies)
{
	TC_URL cURL;

	cURL.parseURL(sRspURL);

	string sRspURLDomain = TC_Common::lower(cURL.getDomain());

	string sRspURLPath  = cURL.getPath();

	for (size_t i = 0; i < vCookies.size(); i++)
	{
		//处理一行SetCookie
		vector<string> v = TC_Common::sepstr<string>(vCookies[i], ";");

		Cookie cookie;

		cookie._isSecure = false;
		cookie._expires  = 0;

		//解析Cookie数据
		for (size_t j = 0; j < v.size(); ++j)
		{
			string::size_type index = v[j].find("=");

			string name;

			string value;

			if (index != string::npos)
			{
				name  = TC_Common::trim(v[j].substr(0, index), " ");

				value = TC_Common::trim(v[j].substr(index + 1));
			}
			else
			{
				name  = TC_Common::trim(v[j]);
			}
			if (TC_Port::strcasecmp(name.c_str(), "secure") == 0)
			{
				cookie._isSecure = true;
			}
			else if (TC_Port::strcasecmp(name.c_str(), "expires") == 0)
			{
				struct tm stTm;
				//兼容时间格式
				//expires=Mon, 09-May-41 08:39:32 GMT
				//expires=Thu, 01-Jan-1970 01:00:00 GMT
				value = TC_Common::replace(value, "-", " ");
				if (value.length() == 27  && value.at(11) == ' ' && value.at(14) == ' ')
				{
					int year = TC_Common::strto<int> (value.substr(12, 2));
					if (year >= 69 && year <= 99)
						value = value.substr(0, 12) + "19" + value.substr(12);
					else
						value = value.substr(0, 12) + "20" + value.substr(12);
				}

				TC_Common::strgmt2tm(value, stTm);

				cookie._expires = TC_Port::timegm(&stTm);
			}
			else if (TC_Port::strcasecmp(name.c_str(), "path") == 0)
			{
				cookie._path = value;
			}
			else if (TC_Port::strcasecmp(name.c_str(), "domain") == 0)
			{
				cookie._domain = value;
			}
			else if (TC_Port::strcasecmp(name.c_str(), "httponly") == 0)
			{
				//TODO
				//cookie._isHttpOnly = true;
			}
			else
				cookie._data.insert(http_cookie_data::value_type(name, value));
		}

		///修正和匹配domain/////////////////////////////////////////
		if (cookie._domain.empty())
			cookie._domain = sRspURLDomain;

		if (!fixDomain(cookie._domain, cookie._domain))
			continue;

		//匹配域名
		if (!matchDomain(cookie._domain, sRspURLDomain))
			continue;

		//修改和匹配path/////////////////////////////
		if (cookie._path.empty())
		{
			string sCookiePath;

			//缺省是全路径
			string sRequest = sRspURLPath;

			string::size_type pos = sRequest.rfind("/");

			if (pos == string::npos)
				sCookiePath = "/";
			else
				sCookiePath = sRequest.substr(0, pos + 1);

			cookie._path = sCookiePath;
		}

		//URL在Path范围内,Cookie 有效
		if (!matchPath(cookie._path, sRspURLPath))
			continue;

		//添加Cookie
		addCookie(cookie);
	}
}

bool TC_HttpCookie::isCookieExpires(const Cookie &cookie) const
{
	//过期了
	if (cookie._expires != 0 && cookie._expires < time(NULL))
		return true;

	return false;
}

size_t TC_HttpCookie::isCookieMatch(const Cookie &cookie, const TC_URL &tURL) const
{
	//域名没有匹配
	if (!matchDomain(cookie._domain, tURL.getDomain()))
		return 0;

	//路径没有匹配
	size_t len = matchPath(cookie._path, tURL.getPath());
	if (len == 0)
		return 0;

	//安全的cookie,不安全的URL
	if (cookie._isSecure && (tURL.getType() != TC_URL::HTTPS))
		return 0;

	return len;
}

void TC_HttpCookie::getCookieForURL(const string &sReqURL, list<TC_HttpCookie::Cookie> &cookies)
{
	TC_URL tURL;

	tURL.parseURL(sReqURL);

	cookies.clear();

	list<Cookie>::iterator it = _cookies.begin();

	while (it != _cookies.end())
	{
		//检查Cookie是否过期
		if (isCookieExpires(*it))
		{
			_cookies.erase(it++);
			continue;
		}

		size_t len = isCookieMatch(*it, tURL);
		if (len == 0)
		{
			++it;
			continue;
		}

		cookies.push_back(*it);

		++it;
	}
}

void TC_HttpCookie::getCookieForURL(const string &sReqURL, string &sCookie)
{
	list<Cookie> cookies;

	sCookie.clear();

	getCookieForURL(sReqURL, cookies);

	list<Cookie>::iterator it = cookies.begin();
	while (it != cookies.end())
	{
		http_cookie_data::iterator itd = it->_data.begin();

		while (itd != it->_data.end())
		{
			//被删除的cookie不输出
			if (itd->first != "" && itd->second != "" && TC_Common::lower(itd->second) != "null"
				&& TC_Common::lower(itd->second) != "deleted")
				sCookie += itd->first + "=" + itd->second + "; ";

			++itd;
		}

		++it;
	}

	//去掉末尾的 "; "
	if (sCookie.length() >= 2)
		sCookie = sCookie.substr(0, sCookie.length() - 2);
}

list<TC_HttpCookie::Cookie> TC_HttpCookie::getSerializeCookie(time_t t)
{
	list<Cookie> cookies;

	list<Cookie>::iterator it = _cookies.begin();

	while (it != _cookies.end())
	{
		if (isCookieExpires(*it))
		{
			_cookies.erase(it++);
			continue;
		}
		else if (it->_expires != 0) //非当前会话的
		{
			cookies.push_back(*it);

			++it;
		}
		else
			++it;
	}

	return cookies;
}

const list<TC_HttpCookie::Cookie> & TC_HttpCookie::getAllCookie()
{
	deleteExpires(time(NULL));

	return _cookies;
}

void TC_HttpCookie::deleteExpires(time_t t, bool bErase)
{
	list<Cookie>::iterator it = _cookies.begin();

	while (it != _cookies.end())
	{
		if (bErase && it->_expires == 0)
		{
			_cookies.erase(it++);
			continue;
		}
		else if (isCookieExpires(*it))
		{
			_cookies.erase(it++);
			continue;
		}
		else
			++it;
	}
}

/********************* TC_HttpResponse ***********************/
void TC_HttpResponse::reset()
{
	TC_Http::reset();

	_status = 200;
	_about  = "OK";
	_version = "HTTP/1.1";

	_iTmpContentLength = 0;

	_iRecvContentLength = 0;
}

vector<string> TC_HttpResponse::getSetCookie() const
{
	return getHeaderMulti("Set-Cookie");
}

void TC_HttpResponse::addContent(const string &sBuffer)
{
	_content += sBuffer;

	_iRecvContentLength += sBuffer.length();
}

void TC_HttpResponse::addContent(const char *buffer, size_t length)
{
	_content.append(buffer, length);

	_iRecvContentLength += length;
}

size_t TC_HttpResponse::parseResponseHeaderString(const char *beginIt, const char *headerIt)
{
	auto it = TC_Port::strnstr(beginIt, "\r\n", headerIt - beginIt);

	assert(it != NULL);

	auto f1 = TC_Port::strnstr(beginIt, " ", it - beginIt);
	if(f1 == NULL)
	{
		throw TC_HttpResponse_Exception("[TC_HttpResponse_Exception::parseResponeHeader] http response parse version format error : " + string(beginIt, headerIt - beginIt));
	}

	auto f2 = TC_Port::strnstr(f1 + 1, " ", it - (f1 + 1));
	if(f1 == NULL)
	{
		throw TC_HttpResponse_Exception("[TC_HttpResponse_Exception::parseResponeHeader] http response parse status format error : " + string(beginIt, headerIt - beginIt));
	}

	_headerLine = string(beginIt, it - beginIt);

	if(TC_Port::strncasecmp(_headerLine.c_str(), "HTTP/", 5) != 0)
	{
		throw TC_HttpResponse_Exception("[TC_HttpResponse_Exception::parseResponeHeader] http response version is not start with 'HTTP/' : " + _headerLine);
	}

	_version    = string(beginIt, f1 - beginIt);

	_status     = TC_Common::strto<int>(string(f1 + 1, f2));

	_about      = string(f2 + 1, it);

	_headComplete = true;

	const size_t contentLength = parseHeaderString(beginIt, headerIt, _headers);

	bool hasTransferEncoding = false;
	bool hasContentLength = false;
	for (const auto &header : _headers)
	{
		const string name = TC_Common::trim(header.first, " \t");
		hasTransferEncoding = hasTransferEncoding || TC_Port::strcasecmp(name.c_str(), "Transfer-Encoding") == 0;
		hasContentLength = hasContentLength || TC_Port::strcasecmp(name.c_str(), "Content-Length") == 0;
	}

	if (hasTransferEncoding && hasContentLength)
	{
		throw TC_HttpResponse_Exception("[TC_HttpResponse_Exception::parseResponeHeader] response contains both Transfer-Encoding and Content-Length");
	}

	_bIsChunked = hasTransferEncoding && checkHeader("Transfer-Encoding", "chunked");

	return contentLength;
}

bool TC_HttpResponse::incrementDecode(TC_NetWorkBuffer &buff)
{
	if(buff.empty())
		return false;

	buff.mergeBuffers();

	size_t length = buff.getBufferLength();

	auto sBuf = buff.getBuffer();

	bool flag = incrementDecode(*sBuf.get());

	buff.subLength(length - sBuf->length());

	return flag;
}

bool TC_HttpResponse::incrementDecode(TC_NetWorkBuffer::Buffer &data)
{
	if(data.empty())
		return false;
	//解析头部
	if (_headLength == 0)
	{
		const char * p = TC_Port::strnstr(data.buffer(), "\r\n\r\n", data.length());
		if(p == NULL)
		{
			return false;
		}

		_headLength = p - data.buffer() + 4;

		_iTmpContentLength = parseResponseHeaderString(data.buffer(), data.buffer() + _headLength);

		//有的网站如果用head方法访问，contentLength会带>0但是不返回数据
		if(_requestType == tars::TC_HttpRequest::REQUEST_HEAD)
			_iTmpContentLength = 0;

		//304的返回码中头里本来就没有Content-Length，也不会有数据体，头收全了就是真正的收全了
		if ( (204 == _status) || (304 == _status) )
		{
			return true;
		}

		data.addReadIdx(_headLength);
//		buff.moveHeader(_headLength);

		//重定向就认为成功了
		if ((_status == 301 || _status == 302) && hasHeader("Location"))
		{
			return true;
		}

		// Content-Length is untrusted; grow only as response bytes are received.
		//是否是chunk编码
		if(_bIsChunked) {
			//删除头部里面
			eraseHeader("Transfer-Encoding");
		}
	}

	if (_bIsChunked)
	{
		while (true)
		{
			const static string sep = "\r\n";

			char* sit = std::search(data.buffer(), data.buffer() + data.length(), sep.c_str(), sep.c_str() + sep.size());

			if (sit == data.buffer() + data.length())
			{
				return false;
			}

//			string header = buff.iteratorToIterator<string>(buff.begin(), sit);

			int iChunkSize    = strtol(data.buffer(), &sit, 16);

			if (iChunkSize <= 0)
			{
				break;     //所有chunk都接收完毕
			}

			if (data.length() < sit - data.buffer() + 2 + (size_t)iChunkSize + 2)
			{
				//没有接收完整的chunk
				return false;
			}

			//接收到一个完整的chunk了
			data.addReadIdx(sit - data.buffer() + 2);
			addContent(data.buffer(), iChunkSize);
//			buff.moveHeader(header.size() + 2);
//			addContent(buff.getHeader<string>(iChunkSize));

			//删除一个chunk
			data.addReadIdx(iChunkSize+2);
//			buff.moveHeader(iChunkSize + 2);
		}

		data.clear();
//		buff.clearBuffers();

		//接收到buffer长度设置好
		setContentLength(_iRecvContentLength);

		return true;
	}
	else
	{
		if (_iTmpContentLength == 0)
		{
			//header长度为0, 但是有body数据
//			addContent(buff.getBuffersString());
			addContent(data.buffer(), data.length());

//			buff.clearBuffers();
			data.clear();

			if(_iRecvContentLength > 0) {
				setContentLength(_iRecvContentLength);
			}

			return true;
		}
		else if (_iTmpContentLength == (size_t) - 1)
		{
			//304的返回码中头没有Content-Length，不会有数据体
			if (_status == 304 || _status == 302)
			{
				return true;
			}

			//header中没长度, 但是有body数据
//			addContent(buff.getBuffersString());
			addContent(data.buffer(), data.length());

//			buff.clearBuffers();

			data.clear();
			if(_iRecvContentLength > 0) {
				setContentLength(_iRecvContentLength);
			}

//			http 收包这里收包并没有收完应该return false
			return false;
		}
		else
		{
			//头部有长度, 接收到长度大于头部为止
//			addContent(buff.getBuffersString());
//			buff.clearBuffers();
			addContent(data.buffer(), data.length());
			data.clear();

			//头部的长度小于接收的内容, 还需要继续增加解析后续的buffer
			if (_iTmpContentLength > _iRecvContentLength)
				return false;

			return true;
		}
	}

	return true;
}

bool TC_HttpResponse::decode(const string &sBuffer)
{
	return decode(sBuffer.c_str(), sBuffer.length());
}

bool TC_HttpResponse::decode(const char *sBuffer, size_t iLength)
{
	assert(sBuffer != NULL);

	const char *pHeader = sBuffer;

	const char *p = TC_Port::strnstr(sBuffer, "\r\n\r\n", iLength);
	if ( p == NULL)
	{
		return false;
	}

	//解析头部
	_iTmpContentLength = parseResponseHeaderString(sBuffer, p + 2);

	//304的返回码中头里本来就没有Content-Length，也不会有数据体，头收全了就是真正的收全了
	if ( (204 == _status) || (304 == _status) )
	{
		return true;
	}

	_headLength = p - sBuffer + 4;

	sBuffer += _headLength;

	//重定向就认为成功了
	if ((_status == 301 || _status == 302) && hasHeader("Location"))
	{
		return true;
	}

	//是否是chunk编码
	if(_bIsChunked) {
		//删除头部里面
		eraseHeader("Transfer-Encoding");
	}

//	_bIsChunked = (getHeader("Transfer-Encoding") == "chunked");

	//删除头部里面
//    eraseHeader("Transfer-Encoding");

	if (_bIsChunked)
	{
		while (true)
		{
			p = TC_Port::strnstr(sBuffer, "\r\n", iLength - (sBuffer - pHeader));
			if (p == NULL)
				return false;

			size_t pos = p - sBuffer;

			//查找当前chunk的大小
			string sChunkSize;
			sChunkSize.insert(sChunkSize.end(), sBuffer, p);
			int iChunkSize    = strtol(sChunkSize.c_str(), NULL, 16);

			if (iChunkSize <= 0)     break;     //所有chunk都接收完毕

			if (strlen(sBuffer) < pos + 2 + (size_t)iChunkSize + 2)
			{
				//没有接收完整的chunk
				return false;
			}

			//接收到一个完整的chunk了
			addContent(p + 2, iChunkSize);

			//删除一个chunk
			sBuffer += pos + 2 + iChunkSize + 2;
		}

		//接收到buffer长度设置好
		setContentLength(_iRecvContentLength);

		return true;
	}
	else
	{
		if (_iTmpContentLength == 0)
		{
			//header长度为0, 但是有body数据
			addContent(sBuffer);

			setContentLength(_iRecvContentLength);

			return true;
		}
		else if (_iTmpContentLength == (size_t) - 1)
		{
			//304的返回码中头没有Content-Length，不会有数据体
			if (_status == 304 || _status == 302)
			{
				return true;
			}

			//header中没长度, 但是有body数据
			addContent(sBuffer);

			setContentLength(_iRecvContentLength);
		}
		else
		{
			//头部有长度, 接收到长度大于头部为止
			addContent(sBuffer);

			//头部的长度小于接收的内容, 还需要继续增加解析后续的buffer
			if (_iTmpContentLength <= _iRecvContentLength)
				return true;
		}
	}

	//body内容长度为0或者没有content-length  且 非chunk模式, 则认为包收全了, 直接返回
	if ((_iTmpContentLength == 0 || _iTmpContentLength == (size_t) - 1) && !_bIsChunked)
		return true;

	return (getContentLength() + getHeadLength() <= iLength);
}

void TC_HttpResponse::encodeHead(string &sRet) const
{

	sRet += _version;
	sRet += " ";
	sRet += TC_Common::tostr(_status);
	sRet += " ";
	sRet += _about;
	sRet += "\r\n";
	genHeader(sRet);
	sRet += "\r\n";
}

string TC_HttpResponse::encode() const
{
	string sRet;
	sRet.reserve(128);
	encodeHead(sRet);
	sRet += _content;

	return sRet;
}

void TC_HttpResponse::encode(vector<char> &buffer) const
{
	string head;
	head.reserve(128);
	encodeHead(head);
	buffer.clear();
	buffer.reserve(head.size() + _content.size());
	buffer.insert(buffer.end(), head.begin(), head.end());
	buffer.insert(buffer.end(), _content.begin(), _content.end());
}

void TC_HttpResponse::setResponse(int status, const string& about, const string& body)
{
	_status = status;
	_about  = about;
	_content = body;

	/*stringstream os;

	os << _version << " " << _status << " " << _about;

	_headerLine = os.str();*/
	_headerLine = "";
	_headerLine += _version;
	_headerLine += " ";
	_headerLine += TC_Common::tostr(_status);
	_headerLine += " ";
	_headerLine += _about;

	setHeader("Content-Length", TC_Common::tostr(_content.length()));
}

void TC_HttpResponse::setResponse(int status, const string& about, const char *sBuffer, size_t iLength)
{
	_status = status;
	_about  = about;

	/*stringstream os;

	os << _version << " " << _status << " " << _about;

	_headerLine = os.str();*/
	_headerLine = "";
	_headerLine += _version;
	_headerLine += " ";
	_headerLine += TC_Common::tostr(_status);
	_headerLine += " ";
	_headerLine += _about;

	if (sBuffer != NULL && iLength > 0)
	{
		_content.assign(sBuffer, iLength);
	}
	else
	{
		_content.clear();
	}


	setHeader("Content-Length", TC_Common::tostr(_content.length()));
}

void TC_HttpResponse::setResponse(const char *sBuffer, size_t iLength)
{
	setResponse(200, "OK", sBuffer, iLength);
}

/********************* TC_HttpRequest ***********************/

void TC_HttpRequest::reset()
{
	TC_Http::reset();

	_httpURL.clear();
}

vector<string> TC_HttpRequest::getCookie()
{
	vector<string> v;

	http_header_type::const_iterator itEnd = _headers.end();

	for ( http_header_type::const_iterator it = _headers.begin(); it != itEnd; ++it)
	{
		if (it->first == "Cookie")
		{
			v.push_back(it->second);
		}
	}

	return v;
}

void TC_HttpRequest::parseURL(const string& sUrl)
{
	_httpURL.parseURL(sUrl);

	//设置Host
	if (!hasHeader("Host"))
	{
		string sPort = _httpURL.isDefaultPort() ? "" : ":" + _httpURL.getPort();

		//缺省端口可以不用放进去
		setHost(_httpURL.getDomain() + sPort);
	}
}

void TC_HttpRequest::setRequest(const string& method, const string &sUrl, const std::string& body, bool bNewCreateHost)
{
	if (TC_Port::strncasecmp(method.c_str(), "GET", 3) == 0)
		setGetRequest(sUrl, bNewCreateHost);
	else if (TC_Port::strncasecmp(method.c_str(), "HEAD", 4) == 0)
		setHeadRequest(sUrl, bNewCreateHost);
	else if (TC_Port::strncasecmp(method.c_str(),  "POST", 4) == 0)
		setPostRequest(sUrl, body, bNewCreateHost);
	else if (TC_Port::strncasecmp(method.c_str(),  "PUT", 3) == 0)
		setPutRequest(sUrl, body, bNewCreateHost);
	else if (TC_Port::strncasecmp(method.c_str(),  "DELETE", 6) == 0)
		setDeleteRequest(sUrl, body, bNewCreateHost);
	else if (TC_Port::strncasecmp(method.c_str(),  "PATH", 5) == 0)
		setPatchRequest(sUrl, body, bNewCreateHost);
}

void TC_HttpRequest::setGetRequest(const string &sUrl, bool bNewCreateHost)
{
	if (bNewCreateHost)
	{
		eraseHeader("Host");
	}

	parseURL(sUrl);

	_requestType    = REQUEST_GET;

	_content        = "";

	eraseHeader("Content-Length");
}

void TC_HttpRequest::setHeadRequest(const string &sUrl, bool bNewCreateHost)
{
	if (bNewCreateHost)
	{
		eraseHeader("Host");
	}

	parseURL(sUrl);

	_requestType    = REQUEST_HEAD;

	_content        = "";

	eraseHeader("Content-Length");
}

void TC_HttpRequest::setPostRequest(const string &sUrl, const string &sPostBody, bool bNewCreateHost)
{
	if (bNewCreateHost)
	{
		eraseHeader("Host");
	}

	parseURL(sUrl);

	_requestType    = REQUEST_POST;

	_content        = sPostBody;

	setHeader("Content-Length", TC_Common::tostr(_content.length()));
}

void TC_HttpRequest::setOptionsRequest(const string &sUrl, bool bNewCreateHost)
{
	if (bNewCreateHost)
	{
		eraseHeader("Host");
	}

	parseURL(sUrl);

	_requestType    = REQUEST_OPTIONS;

	_content        = "";

	eraseHeader("Content-Length");
}

void TC_HttpRequest::setPostRequest(const string &sUrl, const char *sBuffer, size_t iLength, bool bNewCreateHost)
{
	assert(sBuffer != NULL);

	if (bNewCreateHost)
	{
		eraseHeader("Host");
	}

	parseURL(sUrl);

	_requestType    = REQUEST_POST;

	if (iLength > 0)
	{
		_content.assign(sBuffer, iLength);
	}
	else
	{
		_content.clear();
	}

	setHeader("Content-Length", TC_Common::tostr(_content.length()));
}


void TC_HttpRequest::setPutRequest(const string &sUrl, const string &sPostBody, bool bNewCreateHost )
{
	if(bNewCreateHost)
	{
		eraseHeader("Host");
	}

	parseURL(sUrl);

	_requestType    = REQUEST_PUT;

	_content        = sPostBody;

	setHeader("Content-Length", TC_Common::tostr(_content.length()));
}

void TC_HttpRequest::setPatchRequest(const string &sUrl, const string &sPostBody, bool bNewCreateHost )
{
	if(bNewCreateHost)
	{
		eraseHeader("Host");
	}

	parseURL(sUrl);

	_requestType    = REQUEST_PATCH;

	_content        = sPostBody;

	setHeader("Content-Length", TC_Common::tostr(_content.length()));
}


void TC_HttpRequest::setDeleteRequest(const string &sUrl, const string &sPostBody, bool bNewCreateHost )
{
	if(bNewCreateHost)
	{
		eraseHeader("Host");
	}

	parseURL(sUrl);

	_requestType    = REQUEST_DELETE;

	_content        = sPostBody;

	setHeader("Content-Length", TC_Common::tostr(_content.length()));

}

bool TC_HttpRequest::encodeHead(string &out)
{
	const bool body = _requestType == REQUEST_POST || _requestType == REQUEST_PUT ||
	                  _requestType == REQUEST_PATCH || _requestType == REQUEST_DELETE;
	if (body)
		setContentLength(_content.size());
	else if (_requestType != REQUEST_GET && _requestType != REQUEST_OPTIONS && _requestType != REQUEST_HEAD)
		return false;

	out += getMethod();
	out += " ";
	out += _httpURL.getRequest();
	out += " HTTP/1.1\r\n";
	genHeader(out);
	out += "\r\n";
	return body;
}

string TC_HttpRequest::encode()
{
	string out;
	out.reserve(128);
	if (encodeHead(out))
		out += _content;
	return out;
}

void TC_HttpRequest::encode(vector<char> &out)
{
	string head;
	head.reserve(128);
	const bool body = encodeHead(head);
	out.clear();
	out.reserve(head.size() + (body ? _content.size() : 0));
	out.insert(out.end(), head.begin(), head.end());
	if (body)
		out.insert(out.end(), _content.begin(), _content.end());
}

void TC_HttpRequest::encode(TC_NetWorkBuffer &buff)
{
	buff.addBuffer(std::move(encode()));
}

void TC_HttpRequest::encode(shared_ptr<TC_NetWorkBuffer::Buffer>& buff)
{
	buff->addBuffer(std::move(encode()));
}

bool TC_HttpRequest::decode(const string &sBuffer)
{
	return decode(sBuffer.c_str(), sBuffer.length());
}

bool TC_HttpRequest::decode(const vector<char> &sBuffer)
{
	return decode(sBuffer.data(), sBuffer.size());
}

namespace
{
const char *findRequestHeaderEnd(const char *data, size_t size)
{
	while (size >= 4)
	{
		const char *cr = static_cast<const char *>(memchr(data, '\r', size - 3));
		if (!cr) break;
		if (memcmp(cr, "\r\n\r\n", 4) == 0) return cr;
		size -= cr + 1 - data;
		data = cr + 1;
	}
	return nullptr;
}

size_t requestBodyLength(const char *begin, const char *end)
{
	while (begin != end && *begin == ' ') ++begin;
	size_t value = 0;
	for (const char *p = begin; p != end; ++p)
	{
		unsigned digit = static_cast<unsigned>(*p - '0');
		// Preserve the existing conversion for noncanonical or overflowing input.
		if (digit > 9 || value > (size_t(-1) - digit) / 10)
			return TC_Common::strto<size_t>(TC_Common::trim(string(begin, end), " "));
		value = value * 10 + digit;
	}
	return value;
}

int checkHttpMethod(const char *data)
{
	const char *space = static_cast<const char *>(memchr(data, ' ', 10));
	if (!space)
		throw runtime_error("[TC_HttpRequest::checkRequest] http protocol parse error");
	auto method = TC_Http::HEADER.find(string(data, space - data));
	if (method == TC_Http::HEADER.end())
		throw runtime_error("[TC_HttpRequest::checkRequest] protocol not support: " + string(data, 8));
	return method->second;
}

bool chunkedValue(const char *value, const char *end)
{
	while (value < end && (*value == ' ' || *value == '\t')) ++value;
	while (end > value && (end[-1] == ' ' || end[-1] == '\t')) --end;
	return end - value == 7 && TC_Port::strncasecmp(value, "chunked", 7) == 0;
}

bool hasChunkedEncoding(const TC_Http::http_header_type &headers)
{
	auto it = headers.find("Transfer-Encoding");
	if (it == headers.end()) return false;
	const string &value = it->second;
	return chunkedValue(value.data(), value.data() + value.size());
}

// Return whether the body uses chunk framing and report the fixed length otherwise.
bool requestIsChunked(const char *head, const char *header, size_t &length)
{
	const char newline[] = "\r\n";
	const char *line = std::search(head, header, newline, newline + 2);
	length = 0;
	bool chunked = false;
	while (line < header)
	{
		line += 2;
		const char *end = std::search(line, header, newline, newline + 2);
		if (end - line >= 15 && TC_Port::strncasecmp(line, "Content-Length:", 15) == 0)
			length = requestBodyLength(line + 15, end);
		else if (end - line >= 18 && TC_Port::strncasecmp(line, "Transfer-Encoding:", 18) == 0)
		{
			chunked = chunkedValue(line + 18, end);
			if (chunked) break;
		}
		line = end;
	}
	return chunked;
}

}

// Logical offsets survive append, compaction and merge. No borrowed pointers.
struct TC_NetWorkBuffer::HttpProgress
{
	enum Phase : unsigned char { Header, Fixed, Size, Extension, LineFeed, Payload, Complete, Invalid };
	size_t offset = 0;
	size_t remaining = 0;
	Phase phase = Header;
	bool digits = false;
	bool indexed = true;
	int method = 0;
	size_t headLength = 0;
	size_t bodyLength = 0;
	// A bounded index lets decode copy payloads without reparsing size lines.
	std::vector<std::pair<size_t, size_t>> ranges;

	template<class Iterator, class OnChunk>
	bool chunks(Iterator cursor, Iterator end, OnChunk onChunk);
};

void TC_NetWorkBuffer::destroyHttpProgress(HttpProgress *state)
{
	delete state;
}

void TC_NetWorkBuffer::resetHttpProgress()
{
	// Reuse the state across requests, but release potentially large chunk indexes.
	*_http.state = HttpProgress();
}

template<class Iterator, class OnChunk>
bool TC_NetWorkBuffer::HttpProgress::chunks(Iterator cursor, Iterator end, OnChunk onChunk)
{
	// Keep the cursor local while scanning a batch. Persist only logical offsets.
	const size_t limit = offset + static_cast<size_t>(end - cursor);
	while (cursor != end)
	{
		if (phase == Size)
		{
			size_t value = remaining;
			const auto start = cursor;
			while (cursor != end)
			{
				const unsigned char c = *cursor;
				unsigned digit;
				if (c >= '0' && c <= '9') digit = c - '0';
				else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
				else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
				else break;
				if (value > (size_t(-1) - digit) / 16)
				{
					phase = Invalid;
					return false;
				}
				value = value * 16 + digit;
				++cursor;
			}
			digits = digits || cursor != start;
			remaining = value;
			if (cursor == end) break;
			if (!digits || (*cursor != '\r' && *cursor != ';' && *cursor != ' ' && *cursor != '\t'))
			{
				phase = Invalid;
				return false;
			}
			phase = Extension;
		}
		if (phase == Extension)
		{
			while (cursor != end && *cursor != '\r') ++cursor;
			if (cursor == end) break;
			++cursor;
			phase = LineFeed;
		}
		if (phase == LineFeed)
		{
			if (cursor == end) break;
			if (*cursor != '\n' || remaining > size_t(-1) - 2)
			{
				phase = Invalid;
				return false;
			}
			++cursor;
			if (!remaining)
			{
				// Preserve completion at the zero-size line.
				offset = limit - static_cast<size_t>(end - cursor);
				phase = Complete;
				return true;
			}
			onChunk(limit - static_cast<size_t>(end - cursor), remaining);
			remaining += 2; // payload and its trailing CRLF
			phase = Payload;
		}

		const size_t available = end - cursor;
		if (remaining > available)
		{
			remaining -= available;
			break;
		}
		cursor += remaining;
		remaining = 0;
		digits = false;
		phase = Size;
	}
	offset = limit;
	return false;
}

bool TC_HttpRequest::checkRequest(const char *data, size_t length)
{
	if (length < 10) return false;
	checkHttpMethod(data);
	const char *header = findRequestHeaderEnd(data, length);
	if (!header) return false;

	size_t bodyLength;
	if (!requestIsChunked(data, header, bodyLength))
		return bodyLength <= length - static_cast<size_t>(header + 4 - data);

	TC_NetWorkBuffer::HttpProgress state;
	state.phase = TC_NetWorkBuffer::HttpProgress::Size;
	return state.chunks(header + 4, data + length, [](size_t, size_t) {});
}

bool TC_HttpRequest::checkRequest(TC_NetWorkBuffer &buff)
{
	using Progress = TC_NetWorkBuffer::HttpProgress;
	const size_t total = buff.getBufferLength();
	if (total < 10) return false;
	if (!buff._http.state) buff._http.state.reset(new Progress());
	auto &state = *buff._http.state;
	if (state.phase == Progress::Fixed)
		return state.remaining <= total - state.offset;
	if (state.phase == Progress::Complete) return true;
	if (state.phase == Progress::Invalid || total == state.offset) return false;

	const auto first = buff.getBufferPointer();
	const char *data = first.first;
	const size_t available = first.second;
	if (state.phase == Progress::Header)
	{
		if (!state.offset)
		{
			if (available >= 10)
				state.method = checkHttpMethod(data);
			else
				state.method = checkHttpMethod(buff.getHeader<string>(10).data());
		}

		// Only the last three old bytes can overlap a newly completed delimiter.
		const size_t start = state.offset > 3 ? state.offset - 3 : 0;
		const char *header = nullptr;
		if (start < available)
			header = findRequestHeaderEnd(data + start, available - start);

		string gathered;
		if (!header && available < total)
		{
			const char delimiter[] = "\r\n\r\n";
			const size_t from = std::max(start, available > 3 ? available - 3 : size_t(0));
			auto end = buff.end();
			auto found = std::search(buff.httpCursor(from), end, delimiter, delimiter + 4);
			if (found != end)
			{
				size_t length = static_cast<size_t>(found - buff.begin()) + 4;
				gathered = buff.getHeader<string>(length);
				header = gathered.data() + length - 4;
			}
		}
		if (!header)
		{
			state.offset = total;
			return false;
		}

		const char *head = gathered.empty() ? data : gathered.data();
		size_t length;
		const bool chunked = requestIsChunked(head, header, length);
		state.headLength = state.offset = header + 4 - head;
		state.remaining = chunked ? 0 : length;
		state.phase = chunked ? Progress::Size : Progress::Fixed;
	}

	if (state.phase == Progress::Fixed)
		return state.remaining <= total - state.offset;
	if (state.offset == total) return false;
	auto record = [&state](size_t start, size_t length) {
		// Bound per-connection metadata for streams with many tiny chunks.
		if (state.indexed && state.ranges.size() == 1024)
		{
			state.indexed = false;
			state.ranges.clear();
		}
		if (state.indexed) state.ranges.emplace_back(start, length);
		state.bodyLength += length;
	};
	if (available == total)
		return state.chunks(data + state.offset, data + total, record);
	return state.chunks(buff.httpCursor(state.offset), buff.end(), record);
}

bool TC_HttpRequest::decode(const char *data, size_t length)
{
	if (length < 10) return false;
	const int method = checkHttpMethod(data);
	const char *header = findRequestHeaderEnd(data, length);
	if (!header) return false;

	_requestType = method;
	parseRequestHeader(data, header);
	_headLength = header + 4 - data;
	const char *body = header + 4;
	const size_t bytes = length - _headLength;
	if (!hasChunkedEncoding(_headers))
	{
		_content.assign(body, bytes);
		return getContentLength() == bytes;
	}

	using Progress = TC_NetWorkBuffer::HttpProgress;
	Progress state;
	state.phase = Progress::Size;
	_content.clear();
	_content.reserve(bytes);
	auto append = [&](size_t start, size_t n) {
		if (n <= bytes - start) _content.append(body + start, n);
	};
	if (!state.chunks(body, data + length, append) || bytes - state.offset != 2)
		return false;
	if (_content.empty()) return getContentLength() == 0;
	setContentLength(_content.size());
	return true;
}

bool TC_HttpRequest::decode(TC_NetWorkBuffer &buff)
{
	if (!checkRequest(buff)) return false;
	using Progress = TC_NetWorkBuffer::HttpProgress;
	const size_t total = buff.getBufferLength();
	const auto &state = *buff._http.state;
	const bool chunked = state.phase == Progress::Complete;
	// checkRequest historically reports completion at the zero-size line.
	// decode also requires the final two bytes and rejects extra packets.
	if (total - state.offset != (chunked ? 2 : state.remaining)) return false;

	const auto first = buff.getBufferPointer();
	string gathered;
	const char *head = first.first;
	if (first.second < state.headLength)
	{
		gathered = buff.getHeader<string>(state.headLength);
		head = gathered.data();
	}
	_requestType = state.method;
	_headLength = state.headLength;
	parseRequestHeader(head, head + _headLength - 4);
	_content.clear();
	if (!chunked)
	{
		if (hasChunkedEncoding(_headers) || getContentLength() != state.remaining)
			return false;
		_content.reserve(state.remaining);
		auto cursor = buff.begin() + _headLength;
		TC_NetWorkBuffer::appendHttpBytes(_content, cursor, state.remaining);
		return true;
	}

	_content.reserve(state.bodyLength);
	auto cursor = buff.begin();
	size_t copiedThrough = 0;
	auto append = [&](size_t start, size_t n) {
		cursor += start - copiedThrough;
		TC_NetWorkBuffer::appendHttpBytes(_content, cursor, n);
		copiedThrough = start + n;
	};
	if (state.indexed)
	{
		for (const auto &range : state.ranges) append(range.first, range.second);
	}
	else
	{
		// Replay framing in a single forward pass when the bounded index filled.
		Progress replay;
		replay.phase = Progress::Size;
		replay.offset = _headLength;
		if (!replay.chunks(buff.begin() + _headLength, buff.end(), append)) return false;
	}
	if (_content.empty()) return getContentLength() == 0;
	setContentLength(_content.size());
	return true;
}

namespace
{
// The request line has already been parsed by the caller. Only response
// parsing needs a numeric length while constructing the header map.
void readHttpFields(const char *lineEnd, const char *end, TC_Http::http_header_type &headers,
                    size_t *contentLength)
{
	const char newline[] = "\r\n";
	headers.clear();
	while (lineEnd < end)
	{
		const char *line = lineEnd + 2;
		lineEnd = std::search(line, end, newline, newline + 2);
		const char *colon = std::find(line, lineEnd, ':');
		if (colon == lineEnd) continue;
		while (line < colon && *line == ' ') ++line;
		const char *value = colon + 1;
		while (value < lineEnd && *value == ' ') ++value;
		if (contentLength)
		{
			// Some response peers send whitespace before the colon.
			const char *nameEnd = colon;
			while (nameEnd > line && nameEnd[-1] == ' ') --nameEnd;
			if (nameEnd - line == 14 && TC_Port::strncasecmp(line, "Content-Length", 14) == 0)
				*contentLength = requestBodyLength(value, lineEnd);
		}
		headers.emplace(string(line, colon), string(value, lineEnd));
	}
}
}

size_t TC_Http::parseHeaderString(const char *beginIt, const char *headerIt, TC_Http::http_header_type &sHeader)
{
	const char newline[] = "\r\n";
	const char *first = std::search(beginIt, headerIt, newline, newline + 2);
	size_t length = size_t(-1);
	readHttpFields(first, headerIt, sHeader, &length);
	return length;
}

void TC_HttpRequest::parseRequestHeader(const char* szBuffer, const char *header)
{
	const char newline[] = "\r\n";
	const char *p = std::search(szBuffer, header, newline, newline + 2);
	const char *f1 = std::find(szBuffer, p, ' ');
	const char *f2 = f1 == p ? p : std::find(f1 + 1, p, ' ');
	if (f2 == p)
		throw TC_HttpRequest_Exception("[TC_HttpRequest::parseRequestHeader] http request format error: " + string(szBuffer, p));

	//URL地址
	string sURL(f1 + 1, f2 - f1 - 1 );

	//HTTP协议版本
	_version.assign(f2 + 1, p - f2 - 1);

	readHttpFields(p, header, _headers, nullptr);

	_headComplete = true;

	if (TC_Port::strncasecmp(f1 + 1, "https://", 8) != 0 )
	{
		if (TC_Port::strncasecmp(f1 + 1, "http://", 7) != 0 )
		{
			sURL = "http://" + getHost() + sURL;
		}
	}

	parseURL(sURL);
}

void TC_HttpRequest::getHostPort(string &sDomain, uint32_t &iPort)
{
	sDomain = _httpURL.getDomain();

	iPort   = TC_Common::strto<uint32_t>(_httpURL.getPort());
}

const string &TC_HttpRequest::getMethod() const
{
	auto it = TC_Http::HEADER_REVERSE.find(_requestType);
	if(it != TC_Http::HEADER_REVERSE.end())
	{
		return it->second;
	}
	else
	{
		throw TC_HttpRequest_Exception("[TC_HttpRequest::setMethod] http request command error: " + TC_Common::tostr(_requestType));
	}
}

void TC_HttpRequest::setMethod(const char * sMethod)
{
	auto it = TC_Http::HEADER.find(sMethod);
	if(it != TC_Http::HEADER.end())
	{
		_requestType = it->second;
	}
	else
	{
		throw TC_HttpRequest_Exception("[TC_HttpRequest::setMethod] http request command error: " + string(sMethod));
	}
}

void TC_HttpRequest::setPath(const char *path)
{
	_httpURL._sPath = path;
}

void TC_HttpRequest::setDomain(const char * sDomain)
{
	_httpURL._sDomain = sDomain;
}

void TC_HttpRequest::setScheme(const char * sScheme)
{
	_httpURL._sScheme = sScheme;
}

int TC_HttpRequest::sendNetBuffer(TC_NetWorkBuffer &in, TC_TCPClient &tcpClient)
{
	//buf不为空,先发送buffer的内容
	while (!in.empty())
	{
		auto data = in.getBufferPointer();
		assert(data.first != NULL && data.second != 0);

		int iRet = tcpClient.send(data.first, (uint32_t)data.second);

		if (iRet != TC_ClientSocket::EM_SUCCESS)
		{
			return iRet;
		}

		in.moveHeader(data.second);
	}

	return TC_ClientSocket::EM_SUCCESS;
}

int TC_HttpRequest::doRequest(const string &sSendBuffer, TC_TCPClient &tcpClient, TC_HttpResponse &stHttpRsp)
{
	int iRet;

#if TARS_SSL
	shared_ptr<TC_OpenSSL> ssl;
	TC_NetWorkBuffer in(NULL);

#endif

	if(this->_httpURL._iURLType == TC_URL::HTTPS)
	{
#if TARS_SSL
		static thread_local shared_ptr<TC_OpenSSL::CTX> ctx = TC_OpenSSL::newCtx("", "", "", false, "");
//		static thread_local shared_ptr<TC_OpenSSL::CTX> ctx = TC_OpenSSL::newCtx("", string(CMAKE_SOURCE_DIR) + "/certs/client.crt", string(CMAKE_SOURCE_DIR) + "/certs/client.key", false, "");
		ssl = TC_OpenSSL::newSSL(ctx);

		//握手包
		iRet = ssl->doHandshake(in);
		if(iRet != 0)
		{
			return TC_ClientSocket::EM_HTTPS;
		}

		iRet = sendNetBuffer(in, tcpClient);
		if(iRet != TC_ClientSocket::EM_SUCCESS)
		{
			return iRet;
		}
		//接收服务器的握手包
		TC_NetWorkBuffer out(NULL);
		while (true)
		{
			auto recvBuffer = out.getOrCreateBuffer(5 * 1024, 16 * 1024);

			size_t iRecvLen = recvBuffer->left();

			iRet = tcpClient.recv(recvBuffer->free(), iRecvLen);

			if (iRet != TC_ClientSocket::EM_SUCCESS)
			{
				return iRet;
			}

			iRet = ssl->read(recvBuffer->free(), iRecvLen, in);
			if (iRet != 0)
			{
				return iRet;
			}

			iRet = sendNetBuffer(in, tcpClient);
			if(iRet != TC_ClientSocket::EM_SUCCESS)
			{
				return iRet;
			}

			if (ssl->isHandshaked())
			{
				break;
			}
		}

		//获取加密数据
		int ret = ssl->write(sSendBuffer.c_str(), sSendBuffer.length(), in);
		if(ret != 0)
		{
			return TC_ClientSocket::EM_HTTPS;
		}

		//发送实际数据
		iRet = sendNetBuffer(in, tcpClient);
		if(iRet != TC_ClientSocket::EM_SUCCESS)
		{
			return iRet;
		}

#else
		return TC_ClientSocket::EM_HTTPS;
#endif
	}
	else
	{
		iRet = tcpClient.send(sSendBuffer.c_str(), sSendBuffer.length());
		if (iRet != TC_ClientSocket::EM_SUCCESS)
		{
			return iRet;
		}
	}

	stHttpRsp.reset();

	TC_NetWorkBuffer out(NULL);
	TC_NetWorkBuffer *rbuf = &out;

	while (true)
	{
		auto recvBuffer = out.getOrCreateBuffer(5*1024, 16*1024);

		size_t iRecvLen = recvBuffer->left();

		iRet = tcpClient.recv(recvBuffer->free(), iRecvLen);


		if (iRet == TC_ClientSocket::EM_SUCCESS)
		{
			if(this->_httpURL._iURLType == TC_URL::HTTPS)
			{
#if TARS_SSL
				iRet = ssl->read(recvBuffer->free(), iRecvLen, in);
				if (iRet != 0)
				{
					return iRet;
				}

				rbuf = ssl->recvBuffer();
#else
				return TC_ClientSocket::EM_HTTPS;

#endif
			}
			else
			{
					recvBuffer->addWriteIdx(iRecvLen);
					rbuf->addLength(iRecvLen);
				
			}
		}

		stHttpRsp.setRequestType(_requestType);
		
		switch (iRet)
		{
		case TC_ClientSocket::EM_SUCCESS:
			if (stHttpRsp.incrementDecode(*rbuf))
			{
				return TC_ClientSocket::EM_SUCCESS;
			}
			continue;
		case TC_ClientSocket::EM_CLOSE:
			stHttpRsp.incrementDecode(*rbuf);
			return TC_ClientSocket::EM_SUCCESS;
		default:
			return iRet;
		}
	}

	assert(true);

	return 0;
}

int TC_HttpRequest::doRequest(TC_TCPClient& tcpClient, TC_HttpResponse& stHttpRsp)
{
	//只支持短连接模式
	setConnection("close");

	return doRequest(encode(), tcpClient, stHttpRsp);
}

int TC_HttpRequest::doRequest(TC_HttpResponse &stHttpRsp, int iTimeout)
{
	//只支持短连接模式
	setConnection("close");

	string sSendBuffer = encode();

	string sHost;
	uint32_t iPort;

	getHostPort(sHost, iPort);

	TC_TCPClient tcpClient;
	tcpClient.init(sHost, iPort, iTimeout);

	return doRequest(sSendBuffer, tcpClient, stHttpRsp);
}

}


