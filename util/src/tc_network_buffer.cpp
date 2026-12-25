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

#include "util/tc_network_buffer.h"
#include "util/tc_http.h"
#include "util/tc_logger.h"
#include <cmath>
#include <limits>

using namespace std;

namespace tars
{

void TC_NetWorkBuffer::Buffer::alloc(size_t len)
{
	_readIdx		= 0;
	_writeIdx		= 0;

	//没有分配过, 使用当前空间大小
	if(!_buffer)
	{
		if (len <= INLINE_CAPACITY)
		{
			_buffer = _inlineBuf;
			_capacity = len;
			return;
		}
		_capacity = len;
	}

	//当前容量小了, 分配到新的容量
	if(_capacity < len)
	{
		if (_buffer == _inlineBuf && len <= INLINE_CAPACITY)
		{
			_capacity = len;
			return;
		}
		_capacity = len;
		if(_buffer)
		{
			releaseStorage();
		}
	}

	if(!_buffer)
	{
		_buffer = new char[_capacity];
	}
}

void TC_NetWorkBuffer::Buffer::compact()
{
	//还没分配空间, 分配空间
	if(_buffer == NULL)
	{
		alloc(_capacity);
	}

	if(_readIdx != 0)
	{
		assert(_buffer);

		//当前数据+要添加的数据 < 总容量, 可以复用当前空间, 不再分配新空间
		memmove((void *)_buffer, buffer(), length());

		_writeIdx = length();
		_readIdx = 0;
	}

}

//保留当前数据, 并扩展空间, 并移除无效数据
void TC_NetWorkBuffer::Buffer::expansion(size_t len)
{
	if (_capacity < len)
	{
		if (_buffer == _inlineBuf && len <= INLINE_CAPACITY)
		{
			compact();
			_capacity = len;
			return;
		}
		//重新分配空间, 并copy数据
		char *p = new char[len];

		if(_buffer)
		{
			if(length() > 0)
			{
				//之前有数据, copy之前数据到新的缓存
				memcpy((void*)p, buffer(), length());

				_writeIdx = length();
				_readIdx = 0;
			}
			//删除之前空间
			releaseStorage();
		}

		_buffer = p;
		_capacity 	= len;

	}
	else
	{
		//紧凑数据
		compact();
	}
}

void TC_NetWorkBuffer::Buffer::addBuffer(const char *buff, size_t len)
{
	if (!len)
		return;

	const size_t unread = length();
	if (len > (std::numeric_limits<size_t>::max)() - unread)
		throw TC_NetWorkBuffer_Exception("Buffer::addBuffer size overflow");

	const size_t required = unread + len;
	if (!_buffer)
		alloc(required);

	if (required > _capacity)
	{
		if (_buffer == _inlineBuf && required <= INLINE_CAPACITY)
		{
			if (_readIdx != 0)
			{
				compact();
			}
			memcpy((void *)(_buffer + _writeIdx), buff, len);
			_writeIdx = required;
			_capacity = required;
			return;
		}
		char* next = new char[required];
		if (unread)
			memcpy(next, buffer(), unread);
		memcpy(next + unread, buff, len);
		releaseStorage();
		_buffer = next;
		_readIdx = 0;
		_writeIdx = required;
		_capacity = required;
		return;
	}

	if (left() < len)
		compact();
	memcpy(free(), buff, len);
	_writeIdx += len;
}

void TC_NetWorkBuffer::Buffer::replaceBuffer(const char *buff, size_t len)
{
	releaseStorage();

	_buffer  = buff;
	_readIdx = 0;
	_writeIdx= len;
	_capacity= len;
}

void TC_NetWorkBuffer::Buffer::setBuffer(const char *buff, size_t len)
{
	if(_buffer == NULL || _capacity <= len)
	{
		alloc(len);
	}

	_readIdx = 0;
	_writeIdx = 0;

	memcpy((void *)buffer(), buff, len);
	_writeIdx += len;
}

//////////////////////////////////////////////////////////////////////////////////////////

void TC_NetWorkBuffer::addBuffer(const shared_ptr<TC_NetWorkBuffer::Buffer> & buff)
{
	if(buff->empty()) return;

	if (!_first)
		_first = buff;
	else
		_remaining.push_back(buff);
	_length += buff->length();
}

void TC_NetWorkBuffer::addBuffer(const vector<char>& buff)
{
	addBuffer(buff.data(), buff.size());
}

void TC_NetWorkBuffer::addBuffer(const std::string& buff)
{
	addBuffer(buff.c_str(), buff.size());
}

void TC_NetWorkBuffer::addBuffer(const char* buff, size_t length)
{
	if(buff == NULL || length == 0) return;

	size_t capacity = length;
	if(capacity < 1024)
	{
		capacity = 1024;
	}
	//多预留一些空间
	auto data = getOrCreateBuffer(capacity, capacity * 1.5);

	assert(data->left() >= length);

	memcpy((void*)data->free(), buff, length);

	data->addWriteIdx(length);

	_length += length;
}

shared_ptr<TC_NetWorkBuffer::Buffer> TC_NetWorkBuffer::getOrCreateBuffer(size_t minCapacity, size_t maxCapacity)
{
	assert(minCapacity <= maxCapacity );

	if (!_first)
	{
		// A caller may still hold a block after clearBuffers() or mergeBuffers().
		if (!_defaultBuff || _defaultBuff.use_count() != 1 || _defaultBuff->capacity() < maxCapacity)
		{
			auto next = std::make_shared<Buffer>();
			next->alloc(maxCapacity);
			_defaultBuff = std::move(next);
		}
		else
		{
			_defaultBuff->clear();
		}
		_first = _defaultBuff;
		return _first;
	}

	const auto& last = _remaining.empty() ? _first : _remaining.back();
	if (last->left() >= minCapacity)
		return last;

	if (last->_pins.load(std::memory_order_acquire) == 0 &&
		last->capacity() - last->length() >= minCapacity && last->length() * 3 < last->capacity())
	{
		last->compact();
		return last;
	}

	auto next = std::make_shared<Buffer>();
	next->alloc(maxCapacity);
	_remaining.push_back(next);
	return next;
}

void TC_NetWorkBuffer::addLength(size_t length)
{
	this->_length += length;
}

void TC_NetWorkBuffer::subLength(size_t length)
{
	if (_http.state) resetHttpProgress();
	assert(this->_length >= length);
	
	this->_length -= length;
}

void TC_NetWorkBuffer::popFront()
{
	if (_remaining.empty())
	{
		_first.reset();
		return;
	}
	_first = std::move(_remaining.front());
	_remaining.pop_front();
}

void TC_NetWorkBuffer::compute()
{
	if (_http.state) resetHttpProgress();
	while (_first && _first->empty())
		popFront();

	_length = _first ? _first->length() : 0;
	for (const auto& block : _remaining)
		_length += block->length();
}

shared_ptr<TC_NetWorkBuffer::Buffer> TC_NetWorkBuffer::getBuffer()
{
	return _first;
}

TC_NetWorkBuffer::buffer_iterator TC_NetWorkBuffer::begin() const
{
	return buffer_iterator(this, 0);
}

TC_NetWorkBuffer::buffer_iterator TC_NetWorkBuffer::end() const
{
	return buffer_iterator(this,  this->getBufferLength());
}

TC_NetWorkBuffer::buffer_iterator TC_NetWorkBuffer::find(const char *str, size_t length)
{
	return std::search(begin(), end(), str, str + length);
}

// The next unread byte is usually in the last block. Walk backwards over
// newly appended blocks only, even when a request spans thousands of reads.
TC_NetWorkBuffer::buffer_iterator TC_NetWorkBuffer::httpCursor(size_t offset) const
{
	if (offset >= _length || offset < _first->length())
		return buffer_iterator(this, offset);

	size_t limit = _length;
	auto cursor = end();
	auto it = _remaining.end();
	while (it != _remaining.begin())
	{
		--it;
		limit -= (*it)->length();
		if (offset >= limit)
		{
			cursor._it = it;
			cursor._offset = offset;
			cursor._pos = offset - limit;
			return cursor;
		}
	}
	return cursor;
}

void TC_NetWorkBuffer::appendHttpBytes(std::string &out, buffer_iterator &cursor, size_t length)
{
	while (length)
	{
		const auto block = cursor.current();
		const size_t n = std::min(length, block->length() - cursor._pos);
		out.append(block->buffer() + cursor._pos, n);
		cursor += n;
		length -= n;
	}
}

void TC_NetWorkBuffer::clearBuffers()
{
	if (_http.state) resetHttpProgress();
	_first.reset();
	_remaining.clear();
	_length = 0;
}

bool TC_NetWorkBuffer::empty() const
{
	return _length == 0;
}

size_t TC_NetWorkBuffer::getBufferLength() const
{
	return _length;
}

pair<const char*, size_t> TC_NetWorkBuffer::getBufferPointer() const
{
	if(empty())
	{
		return make_pair((const char*)NULL, 0);
	}

	return make_pair(_first->buffer(), _first->length());
}

const char* TC_NetWorkBuffer::getContiguousBuffer(size_t offset, size_t length) const
{
	if (!length || offset > _length || length > _length - offset)
		return nullptr;

	const Buffer* block = _first.get();
	auto it = _remaining.begin();
	while (offset >= block->length())
	{
		offset -= block->length();
		if (it == _remaining.end())
			return nullptr;
		block = (it++)->get();
	}
	return length <= block->length() - offset ? block->buffer() + offset : nullptr;
}

TC_NetWorkBuffer::BufferSlice TC_NetWorkBuffer::pinContiguousBuffer(size_t offset, size_t length) const
{
	if (!length || offset > _length || length > _length - offset)
		return {};

	buffer_iterator position(this, offset);
	if (position.contiguousSize() >= length)
		return BufferSlice(position._it == _remaining.end() ? _first : *position._it,
		                   position.operator->(), length);
	return {};
}

const char * TC_NetWorkBuffer::mergeBuffers()
{
	if (!_remaining.empty())
	{
		auto merged = std::make_shared<Buffer>();
		getBuffers(merged);
		_first = std::move(merged);
		_remaining.clear();
	}
	return _first ? _first->buffer() : nullptr;
}

size_t TC_NetWorkBuffer::getBuffers(char *buffer, size_t length) const
{
	assert(length <= getBufferLength());
	if (!length)
		return 0;

	size_t pos = min(length, _first->length());
	if (pos)
		memcpy(buffer, _first->buffer(), pos);
	for (const auto& block : _remaining)
	{
		if (pos == length)
			break;
		const size_t n = min(length - pos, block->length());
		if (n)
			memcpy(buffer + pos, block->buffer(), n);
		pos += n;
	}
	return pos;
}

string TC_NetWorkBuffer::getBuffersString() const
{
	string buffer;
	buffer.resize(_length);
	if (_length > 0)
	{
		getBuffers(&buffer[0], _length);
	}
	return buffer;
}

vector<char> TC_NetWorkBuffer::getBuffers() const
{
	vector<char> buffer;
	buffer.resize(_length);
	if (_length > 0)
	{
		getBuffers(&buffer[0], _length);
	}
	return buffer;
}

void TC_NetWorkBuffer::getBuffers(shared_ptr<Buffer> &buff) const
{
	buff->alloc(_length);

	getBuffers(buff->buffer(), _length);

	buff->addWriteIdx(_length);
}

template<typename Container>
bool TC_NetWorkBuffer::copyHeader(size_t len, Container& buffer) const
{
	if (_length < len)
		return false;
	if (!len)
	{
		buffer.clear();
		return true;
	}

	// Copy directly into the destination without first zero-filling it.
	const auto& first = _first;
	if (first->length() >= len)
	{
		buffer.assign(first->buffer(), first->buffer() + len);
		return true;
	}

	buffer.clear();
	buffer.reserve(len);
	if (!first->empty())
	{
		buffer.insert(buffer.end(), first->buffer(), first->buffer() + first->length());
		len -= first->length();
	}
	for (const auto& block : _remaining)
	{
		const size_t n = min(len, block->length());
		if (!n)
			continue;
		buffer.insert(buffer.end(), block->buffer(), block->buffer() + n);
		len -= n;
		if (!len)
			break;
	}
	return true;
}

bool TC_NetWorkBuffer::getHeader(size_t len, std::string &buffer) const
{
	return copyHeader(len, buffer);
}

bool TC_NetWorkBuffer::getHeader(size_t len, std::vector<char> &buffer) const
{
	return copyHeader(len, buffer);
}

bool TC_NetWorkBuffer::moveHeader(size_t len)
{
	if (_length < len)
		return false;
	if (len && _http.state) resetHttpProgress();

	while (len)
	{
		const auto& block = _first;
		const size_t n = min(len, min(block->length(), size_t(UINT32_MAX)));
		block->addReadIdx(static_cast<uint32_t>(n));
		_length -= n;
		len -= n;
		if (block->empty())
			popFront();
	}
	return true;
}

uint8_t TC_NetWorkBuffer::getValueOf1() const
{
	return getValue<uint8_t>();
}

uint16_t TC_NetWorkBuffer::getValueOf2() const
{
	return getValue<uint16_t>();
}

uint32_t TC_NetWorkBuffer::getValueOf4() const
{
	return getValue<uint32_t>();
}

TC_NetWorkBuffer::PACKET_TYPE TC_NetWorkBuffer::parseBufferOf1(vector<char> &buffer, uint8_t minLength, uint8_t maxLength)
{
	return parseBuffer<uint8_t>(buffer, minLength, maxLength);
}

TC_NetWorkBuffer::PACKET_TYPE TC_NetWorkBuffer::parseBufferOf2(vector<char> &buffer, uint16_t minLength, uint16_t maxLength)
{
	return parseBuffer<uint16_t>(buffer, minLength, maxLength);
}

TC_NetWorkBuffer::PACKET_TYPE TC_NetWorkBuffer::parseBufferOf4(vector<char> &buffer, uint32_t minLength, uint32_t maxLength)
{
	return parseBuffer<uint32_t>(buffer, minLength, maxLength);
}

TC_NetWorkBuffer::PACKET_TYPE TC_NetWorkBuffer::checkHttp()
{
	try
	{
		bool b = TC_HttpRequest::checkRequest(*this);

		return b ? PACKET_FULL : PACKET_LESS;
	}
	catch (exception &ex)
	{
		return PACKET_ERR;
	}

	return PACKET_LESS;
}

TC_NetWorkBuffer::PACKET_TYPE TC_NetWorkBuffer::parseHttp(TC_NetWorkBuffer&in, vector<char> &out)
{
	const auto result = in.checkHttp();
	if (result != PACKET_FULL) return result;

	// Preserve the raw packet contract, reusing the caller's allocation.
	out.clear();
	out.reserve(in._length);
	auto append = [&out](const shared_ptr<Buffer> &block) {
		if (!block->empty())
			out.insert(out.end(), block->buffer(), block->buffer() + block->length());
	};
	append(in._first);
	for (const auto &block : in._remaining) append(block);
	in.clearBuffers();
	return result;
}


TC_NetWorkBuffer::PACKET_TYPE TC_NetWorkBuffer::parseEcho(TC_NetWorkBuffer&in, vector<char> &out)
{
	try
	{
		if(in.empty())
		{
			return TC_NetWorkBuffer::PACKET_LESS;
		}
		out = in.getBuffers();
		in.clearBuffers();
		return TC_NetWorkBuffer::PACKET_FULL;
	}
	catch (exception &ex)
	{
		return TC_NetWorkBuffer::PACKET_ERR;
	}

	return TC_NetWorkBuffer::PACKET_LESS;             //表示收到的包不完全
}

}
