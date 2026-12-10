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
#pragma once

#include <cstring>
#include <list>
#include <vector>
#include <functional>
#include <iostream>
#include <memory>
#include <atomic>
#include <array>
#include "util/tc_platform.h"
#include "util/tc_socket.h"
#include "util/tc_tls_pool.h"

/////////////////////////////////////////////////
/**
 * @file  tc_network_buffer.h
 * @brief  网络buffer缓冲类
 * @brief  Network buffer class
 *
 * @author  ruanshudong@qq.com
 */
/////////////////////////////////////////////////

/**
 * @brief 网络buffer解析, 主要目的是避免buffer的copy, 提速
 * @brief Network buffer resolution, the main purpose is to avoid buffer copy, speed up
 *
 * TC_NetWorkBuffer说明:
 * - TC_NetWorkBuffer主要用于网络的收发, 设计的目标是减少内存copy
 * - Buffer对象是TC_NetWorkBuffer子类, 描述了一个完整连续的空间的buffer
 * - TC_NetWorkBuffer是由多个Buffer连接到一起构成
 *
 * Buffer说明:
 * - Buffer描述了一整块连续的内存
 * - 它有几个pos来描述: 读索引: readIdx, 写索引: writeIdx, 容量: capacity
 * - Buffer中当前有效数据是从: [readIdx, writeIdx)
 */

namespace tars
{

/**
* @brief
*/
struct TC_NetWorkBuffer_Exception : public TC_Exception
{
	TC_NetWorkBuffer_Exception(const string &sBuffer) : TC_Exception(sBuffer){};
	~TC_NetWorkBuffer_Exception() {};
};

class UTIL_DLL_API TC_NetWorkBuffer
{
public:
	////////////////////////////////////////////////////////////////////////////
	/**
	 * 定义协议解析的返回值
	 * Define return values for protocol resolution
	 */
	enum PACKET_TYPE
	{
		PACKET_LESS = 0,
		PACKET_FULL = 1,
		PACKET_FULL_CLOSE = 2,  ///< 收到完整包，并需要结束session，如: http close情况, 只在客户端协议解析中生成, 服务端相当于PACKET_FULL
		PACKET_ERR  = -1,
	};

	/**
	 * 定义协议解析器接口
	 * Define Protocol Resolver Interface
	 */
	typedef std::function<PACKET_TYPE(TC_NetWorkBuffer &, vector<char> &)> protocol_functor;

	/**
	   * buffer
	   */
	class BufferSlice;

	class UTIL_DLL_API Buffer
	{
	public:

		/**
		 * buffer构造
		 */
		Buffer() {}

		/**
		 * 直接用数据构造
		 * @param buff
		 * @param len
		 */
		Buffer(const char *buff, size_t len) { addBuffer(buff,len); }

		explicit Buffer(std::vector<char>&& data)
			: _buffer(data.data()), _writeIdx(data.size()), _capacity(data.size()),
			  _vectorStorage(new std::vector<char>(std::move(data)))
		{}

		static inline shared_ptr<Buffer> makePooled()
		{
			return makePooledShared<Buffer>();
		}

		/**
		 * 析构函数
		 */
		~Buffer()
		{
			releaseStorage();
		}

		/**
		 * 清除_readIdx, _writeIdx值
		 * 不释放buffer内存空间
		 */
		inline void clear()
		{
			_readIdx = 0;
			_writeIdx = 0;
		}

		/**
		 * buffer是否是空的
		 * @return
		 */
		inline bool empty() const { assert(_readIdx <= _writeIdx); return _readIdx == _writeIdx; }

		/**
		 *  清除当前数据并分配空间(拥有buffer的生命周期)
		 *  如果buffer当前容量已经大于len, 则不重新分配, 只是清除数据
		 */
		void alloc(size_t len);

		/**
		 * 保留当前数据, 有需要则扩展空间容量, 并移除无效数据
		 *
		 * @param capacity, 拓展后的空间容量, 如果当前容量>capacity, 保持
		 */
		void expansion(size_t capacity);

		/**
		 * 压缩空间, 剔除无效数据, 相当于把有效数据copy到头部
		 */
		void compact();

		/**
		 *  copy数据到空间(增加到最后)
		 */
		inline void addBuffer(const string &buff) { addBuffer(buff.data(), buff.size()); }

		/**
		 *  copy数据到空间(增加到最后)
		 */
		inline void addBuffer(const vector<char> &buff) { addBuffer(buff.data(), buff.size()); }

		/**
		 *  copy数据到空间(增加到最后)
		 */
		void addBuffer(const char *buff, size_t len);

		/**
		 *  替换buffer, 不做数据copy, 只是设置buff指针, 后续buff的生命周期被Buffer管理了
		 *  @param buff, 指针
		 *  @param len, buff长度
		 */
		void replaceBuffer(const char *buff, size_t len);

		/**
		 *  设置buffer, 做数据copy
		 */
		void setBuffer(const char *buff, size_t len);

		/**
		 * 设置buffer, 数据copy
		 * @param buff
		 */
		inline void setBuffer(const vector<char> &buff)
		{
			setBuffer(buff.data(), buff.size());
		}

		/**
		 * 设置buffer, 数据copy
		 * @param buff
		 */
		inline void setBuffer(const string &buff)
		{
			setBuffer(buff.c_str(), buff.size());
		}

		/**
		 * 可读取的buffer首地址
		 * @return
		 */
		inline char *buffer() { return (char*)_buffer + _readIdx; }

		/**
		 * 可读取的buffer首地址
		 * @return
		 */
		inline const char *buffer() const { return _buffer + _readIdx; }

		/**
		 * 可写入的buffer首地址
		 * @return
		 */
		inline char *free() { return (char*)_buffer + _writeIdx; }

		/**
		 * 可写入的buffer首地址
		 * @return
		 */
		inline const char *free() const { return _buffer + _writeIdx; }

		/**
		 * 有效buffer的长度
		 * @return
		 */
		inline size_t length() const { return _writeIdx - _readIdx; }

		/**
		 * 整个buffer的容量
		 * @return
		 */
		inline size_t capacity() const { return _capacity; }

		/**
		 * buffer中剩余可写入数据容量
		 * @return
		 */
		inline size_t left() const { return _capacity - _writeIdx; }

		/**
		 * 读索引
		 * @return
		 */
		inline size_t readIdx() const { return _readIdx; }

		/**
		 * 写索引
		 * @return
		 */
		inline size_t writeIdx() const { return _writeIdx; }

		/**
		 * 获取偏移为offset的有效数据的字节
		 * @param offset
		 * @return
		 */
		inline char &at(size_t offset)
		{
			if(_readIdx + offset >= _writeIdx )
				throw TC_NetWorkBuffer_Exception("[TC_NetWorkBuffer::Buffer] at '" + TC_Common::tostr(offset) + "' offset overflow");
			return *(char*)(_buffer + _readIdx + offset);
		}

		/**
		 * 获取偏移为offset的有效数据的字节
		 * @param offset
		 * @return
		 */
		inline char at(size_t offset) const
		{
			if(_readIdx + offset >= _writeIdx )
				throw TC_NetWorkBuffer_Exception("[TC_NetWorkBuffer::Buffer] at '" + TC_Common::tostr(offset) + "' offset overflow.");
			return *(char*)(_buffer + _readIdx + offset);
		}

		/**
		 * 增加读索引
		 * @param len
		 */
		inline void addReadIdx(uint32_t len)
		{
			if(_readIdx + len > _writeIdx)
			{
				throw TC_NetWorkBuffer_Exception("[TC_NetWorkBuffer::Buffer::addReadIdx] len:" + TC_Common::tostr(len) + " overflow.");
			}

			_readIdx += len;
		}

		/**
		 * 增加写索引
		 * @param len
		 */
		inline void addWriteIdx(uint32_t len)
		{
			if(len > left())
			{
				throw TC_NetWorkBuffer_Exception("[TC_NetWorkBuffer::Buffer::addWriteIdx] len:" + TC_Common::tostr(len) + " overflow.");
			}

//			assert(ret <= left());

			_writeIdx += len;
		}

		friend class TC_NetWorkBuffer;
		friend class BufferSlice;
		std::atomic<size_t> _pins{0};
	protected:
		/**
		 * buffer pointer, 内存空间:[0, _capacity), 实际数据: [_readIdx, _writeIdx)
		 */
		const char *	_buffer 	= NULL;

		/**
		 * buffer 可读数据索引, 从_readIdx开始可以读数据, 直到读取到<_writeIdx
		 */
		size_t          _readIdx 	= 0;

		/**
		 * buffer 可写数据索引, 从_writeIdx开始可以写数据, 知道写到<_capacity
		 */
		size_t			_writeIdx 	= 0;

		/**
		 * 总内存空间
		 */
		size_t			_capacity 	= 1024*8;

	private:
		static constexpr size_t INLINE_CAPACITY = 256;

		void releaseStorage()
		{
			if (_vectorStorage)
				_vectorStorage.reset();
			else if (_buffer != _inlineBuf)
				delete[] _buffer;
			_buffer = nullptr;
		}

		std::unique_ptr<std::vector<char>> _vectorStorage;
		char _inlineBuf[INLINE_CAPACITY];
	};

	using SendSegments = std::array<std::shared_ptr<Buffer>, 3>;

	class BufferSlice
	{
	public:
		BufferSlice() = default;
		BufferSlice(BufferSlice&&) noexcept = default;
		BufferSlice& operator=(BufferSlice&& other) noexcept
		{
			if (this != &other)
			{
				BufferSlice previous(std::move(*this));
				_owner = std::move(other._owner);
				data = other.data;
				size = other.size;
			}
			return *this;
		}

		~BufferSlice()
		{
			if (_owner)
				_owner->_pins.fetch_sub(1, std::memory_order_release);
		}

		explicit operator bool() const { return static_cast<bool>(_owner); }
		const char* data = nullptr;
		size_t size = 0;

	private:
		BufferSlice(const std::shared_ptr<Buffer>& owner, const char* data, size_t size)
			: data(data), size(size), _owner(owner)
		{
			_owner->_pins.fetch_add(1, std::memory_order_relaxed);
		}

		std::shared_ptr<Buffer> _owner;
		friend class TC_NetWorkBuffer;
	};

	using slice_protocol_functor = PACKET_TYPE (*)(TC_NetWorkBuffer&, BufferSlice&, vector<char>&);

	typedef std::list<std::shared_ptr<Buffer>>::const_iterator buffer_list_iterator;

	class buffer_iterator
	{
	public:
		typedef char value_type;
		typedef char* pointer;
		typedef char& reference;
		typedef std::ptrdiff_t difference_type;
		typedef std::random_access_iterator_tag iterator_category;
		
		buffer_iterator(const TC_NetWorkBuffer *buffer, size_t offset) : _buffer(buffer)
		{
			parseOffset(offset);
		}

		bool operator==(const buffer_iterator& it) const
		{
			return _buffer == it._buffer && _offset == it._offset;
		}

		bool operator!=(const buffer_iterator& it) const
		{
			return !(*this == it);
		}

		char & operator *()
		{
			return current()->buffer()[_pos];
		}

		char * operator ->()
		{
			return &current()->buffer()[_pos];
		}

		char& operator *() const
		{
			return current()->buffer()[_pos];
		}

		const char* operator ->() const
		{
			return &current()->buffer()[_pos];
		}

		// Number of bytes available without moving to the next block.
		size_t contiguousSize() const
		{
			return _offset < _buffer->_length ? current()->length() - _pos : 0;
		}

		buffer_iterator operator +(size_t n) const
		{
			return buffer_iterator(_buffer, _offset + n);
		}

		buffer_iterator operator += (size_t n)
		{
			// Preserve offset arithmetic for out-of-range and wrapped negative steps.
			if (n > _buffer->_length - _offset)
			{
				parseOffset(_offset + n);
				return *this;
			}
			// Walk forward from the current block instead of rescanning the list.
			while (n && _offset < _buffer->_length)
			{
				size_t left = current()->length() - _pos;
				if (n < left)
				{
					_pos += n;
					_offset += n;
					break;
				}
				_pos += left - 1;
				_offset += left - 1;
				n -= left;
				++(*this);
			}
			return *this;
		}

		difference_type operator -(const buffer_iterator &n) const
		{
			return _offset - n._offset;
		}

		buffer_iterator operator -(size_t n) const
		{
			return buffer_iterator(_buffer, _offset - n);
		}

		bool  operator < (const buffer_iterator n) const
		{
			return _offset<n._offset;
		}

		bool  operator <= (const buffer_iterator n) const
		{
			return _offset<=n._offset;
		}

		bool  operator > (const buffer_iterator n) const
		{
			return _offset>n._offset;
		}

		bool  operator >= (const buffer_iterator n) const
		{
			return _offset>=n._offset;
		}

		buffer_iterator& operator ++()
		{
			if (_offset >= _buffer->_length)
				return *this;

			++_offset;
			if (++_pos == current()->length())
			{
				_pos = 0;
				if (_it == _buffer->_remaining.end())
					_it = _buffer->_remaining.begin();
				else
					++_it;
				while (_it != _buffer->_remaining.end() && (*_it)->empty())
					++_it;
			}
			return *this;
		}

		buffer_iterator operator ++(int)
		{
			buffer_iterator previous(*this);
			++(*this);
			return previous;
		}

	protected:
		// For a dereferenceable position, end() denotes the inline first block.
		// The absolute offset distinguishes it from the end of the byte stream.
		Buffer* current() const
		{
			return _it == _buffer->_remaining.end() ? _buffer->_first.get() : _it->get();
		}

		void parseOffset(size_t offset)
		{
			_it = _buffer->_remaining.end();
			_pos = 0;
			if (offset >= _buffer->_length)
			{
				_offset = _buffer->_length;
				return;
			}

			_offset = offset;
			if (offset < _buffer->_first->length())
			{
				_pos = offset;
				return;
			}
			offset -= _buffer->_first->length();
			for (_it = _buffer->_remaining.begin(); _it != _buffer->_remaining.end(); ++_it)
			{
				if (offset < (*_it)->length())
				{
					_pos = offset;
					return;
				}
				offset -= (*_it)->length();
			}
			_offset = _buffer->_length;
		}

		friend class TC_NetWorkBuffer;

	protected:
		const TC_NetWorkBuffer* _buffer;
		buffer_list_iterator    _it;
		size_t                  _offset = 0;
		size_t                  _pos = 0;
	};

	/**
	 * 必须以connection来构造(不同服务模型中获取的对象不一样, 需要自己强制转换)
	 * Must be constructed as a connection (different service models get different objects and need to cast themselves)
	 * @param buff
	 */
	TC_NetWorkBuffer(void *connection) { _connection = connection; }

	/**
	 * deconstruct
	 * @param buff
	 */
	~TC_NetWorkBuffer()
	{
		if(_deconstruct)
		{
			_deconstruct(this);
		}
	}

	/**
	 * 获取connection, 不同服务模型中获取的对象不一样, 需要自己强制转换
	 * Get connection, get different objects in different service models, need to force conversion yourself
	 * @param buff
	 */
	void* getConnection() { return _connection; }

	/**
	 * 获取connection, 不同服务模型中获取的对象不一样, 需要自己强制转换
	 * Get connection, get different objects in different service models, need to force conversion yourself
	 * @param buff
	 */
	void setConnection(void *connection) { _connection = connection; }

	/**
	 * 设置上下文数据, 可以业务存放数据
	 * Set up context data to allow business to store data
	 * @param buff
	 */
	void setContextData(void *contextData, std::function<void(TC_NetWorkBuffer*)> deconstruct = std::function<void(TC_NetWorkBuffer*)>() ) { _contextData = contextData; _deconstruct = deconstruct; }

	/**
	 * 获取上下文数据,  给业务存放数据
	 * Get context data, store data for business
	 * @param buff
	 */
	void *getContextData() { return _contextData; }

	/**
	 * 增加buffer
	 * Add buffer
	 * @param buff
	 */
	void addBuffer(const std::shared_ptr<Buffer> & buff);

	/**
	 * 增加buffer
	 * Add buffer
	 * @param buff
	 */
	void addBuffer(const std::vector<char>& buff);

	/**
	 * 增加buffer
	 * Add buffer
	 * @param buff
	 */
	void addBuffer(const std::string& buff);

	/**
     * 增加buffer
	 * Add buffer
     * @param buff
     * @param length
     */
	void addBuffer(const char* buff, size_t length);

	/**
	 * 获取或者创建一个Buffer, 保证返回的Buffer至少有minCapacity, 最多有maxCapacity的剩余容量!
	 * @param minLeftCapacity
	 * @param maxLeftCapacity
	 * @return
	 */
	shared_ptr<Buffer> getOrCreateBuffer(size_t minLeftCapacity, size_t maxLeftCapacity);

	/**
	 * 添加数据长度(仅仅调整总体长度, 不调整BufferList中的任何内容)
	 */
	void addLength(size_t length);

	/**
	 * 减去长度(仅仅调整总体长度, 不调整BufferList中的任何内容)
	 */
	void subLength(size_t length);

	/**
	 * 根据当前buffer重新计算length信息
	 */ 
	void compute();

	/**
	 * 获取第一个Buffer对象, 如果不存在则返回空对象
	 * @return
	 */
	shared_ptr<Buffer> getBuffer();

	/**
	 * begin
	 * @return
	 */
	buffer_iterator begin() const;

	/**
	 * end
	 * @return
	 */
	buffer_iterator end() const;

	/**
	 * 查找
	 * Search
	 * @param str
	 * @param length
	 * @return
	 */
	buffer_iterator find(const char *str, size_t length);

	/**
	 * 获取从开头到迭代器(前一个, 不包括迭代器本身)所有buffer
	 * Gets all buffers from the beginning to the iterator (the previous one excluding the iterator itself)
	 * T: string or vector<char>
	 * @param it
	 * @return
	 */
	template<typename T>
	T iteratorToIterator(const buffer_iterator &sit, const buffer_iterator &eit)
	{
		T buff;

		if(sit == end() || sit == eit)
		{
			return buff;
		}

		if(sit > eit)
		{
			throw TC_NetWorkBuffer_Exception("[TC_NetWorkBuffer::iteratorToIterator] sit > eit error");
		}

		buff.resize(eit - sit);

		std::copy(sit, eit, buff.begin());

		return buff;
	}

	/**
	 * 匹配到对应buff, 获取之前的buffer
	 * Match to the corresponding buffer, get the previous buffer
	 * T: string or vector<char>
	 * @param sep
	 * @param length
	 * @return
	 */
	template<typename T>
	T getPrefixBuffer(const char *sep, size_t length)
	{
		T buff;
		auto sit = std::search(begin(), end(), sep, sep + length);

		if(sit == end())
		{
			return buff;
		}

		return iteratorToIterator<T>(begin(), sit);
	}

	/**
     * 清空所有buffer
	 * Empty all buffers
     */
	void clearBuffers();

	/**
	 * 是否为空的
	 * Is it empty
	 */
	bool empty() const;

	/**
	 * 返回所有buffer累计的字节数
	 * Returns the cumulative number of bytes for all buffers
	 * @return size_t
	 */
	size_t getBufferLength() const;

	/**
	 * buffer list length
	 * @return
	 */
	size_t listSize() const { return (_first ? 1 : 0) + _remaining.size(); }

	/**
	 * 获取第一块有效数据buffer的指针, 可以用来发送数据
	 * A pointer to get the first valid data buffer that can be used to send data
	 * @return
	 */
	pair<const char*, size_t> getBufferPointer() const;

	// Borrow a nonempty range until the next buffer mutation. Returns nullptr
	// for an incomplete range or one spanning multiple blocks.
	const char* getContiguousBuffer(size_t offset, size_t length) const;

	// Keep a contiguous range valid while the receive buffer consumes or appends data.
	BufferSlice pinContiguousBuffer(size_t offset, size_t length) const;

	/**
	 * 将链表上的所有buffer拼接起来
	 * Stitch together all buffers on the list
	 * @return const char *, 返回第一个数据buffer的指针, 为空则返回NULL
	 * @return const char *, Returns a pointer to the first data buffer, or NULL if empty
	 */
	const char * mergeBuffers();

	/**
	 * 返回所有buffer(将所有buffer拼接起来, 注意性能)
	 * Return all buffers (stitch all buffers together, pay attention to performance)
	 * @param buff, return buff
	 * @return
	 */
	void getBuffers(shared_ptr<Buffer> &buff) const;

	/**
	 * 返回所有buffer(将所有buffer拼接起来, 注意性能)
	 * Return all buffers (stitch all buffers together, pay attention to performance)
	 * @return string
	 */
	vector<char> getBuffers() const;

	/**
	 * 返回所有buffer(将所有buffer拼接起来, 注意性能)
	 * Return all buffers (stitch all buffers together, pay attention to performance)
	 * @return string
	 */
	string getBuffersString() const;

	/**
	 * 读取len字节的buffer(避免len个字节被分割到多个buffer的情况)(注意: 不往后移动)
	 * Read buffer of len bytes (to avoid splitting len bytes into multiple buffers) (Note: Do not move backwards)
	 * @param len
	 * @return
	 */
	bool getHeader(size_t len, std::string &buffer) const;

	/**
	 * 读取len字节的buffer(避免len个字节被分割到多个buffer的情况)(注意: 不往后移动)
	 * Read buffer of len bytes (to avoid splitting len bytes into multiple buffers) (Note: Do not move backwards)
	 * @param len
	 * @return
	 */
	bool getHeader(size_t len, std::vector<char> &buffer) const;

	/**
	 * 读取len字节的buffer(避免len个字节被分割到多个buffer的情况)(注意: 不往后移动)
	 * Read buffer of len bytes (to avoid splitting len bytes into multiple buffers) (Note: Do not move backwards)
	 * getHeader<string>(10), getHeader<vector<char>>(10);
	 * @param len
	 * @return 不够会抛异常TC_NetWorkBuffer_Exception
	 */
	template<typename T>
	T getHeader(size_t len) const
	{
		if(getBufferLength() < len)
		{
			throw TC_NetWorkBuffer_Exception("[TC_NetWorkBuffer::getHeader] no enough buff(" + TC_Common::tostr(getBufferLength()) + ") to get(" + TC_Common::tostr(len) + ")");
		}

		T buffer;

		if(len == 0)
		{
			return buffer;
		}

		buffer.resize(len);

		getBuffers(&buffer[0], len);

		return buffer;
	}

	/**
	 * 往后移动len个字节
	 * Move len bytes backward
	 * @param len
	 */
	bool moveHeader(size_t len);

	/**
	* 取二个字节(字节序)的整型值, 如果长度<1, 返回0
	* Take an integer value of two bytes (byte order), and return 0 if the length is less than 1
	* @return int8_t
	*/
	uint8_t getValueOf1() const;

	/**
	* 取二个字节(字节序)的整型值, 如果长度<2, 返回0
	* Take an integer value of two bytes (byte order), and return 0 if the length is less than 2
	* @return int16_t
	*/
	uint16_t getValueOf2() const;

	/**
	 * 取四个字节(字节序)的整型值, 如果长度<4, 返回0
	 * Take an integer value of four bytes (byte order), and return 0 if the length is less than 4
	 * @return int32_t
	 */
	uint32_t getValueOf4() const;

	/**
	 * http协议判读
	 * HTTP protocol interpretation
	 * @return
	 */
	TC_NetWorkBuffer::PACKET_TYPE checkHttp();

	/**
	* 解析一个包头是1字节的包, 把包体解析出来(解析后, 往后移动)
	* Parse a package with a 1-byte header and parse out the package body (move back after parsing)
	* 注意: buffer只返回包体, 不包括头部的1个字节的长度
	* Note: Buffer only returns the package, not including the length of one byte of the head
	* @param buffer, 输出的buffer
	* @param buffer, Output buffer
	* @param minLength, buffer最小长度, 如果小于, 则认为是错误包, 会返回PACKET_ERR
	* @param minLength, minimum buffer length, if less than, is considered an error package and returns PACKET_ERR
	* @param maxLength, buffer最大长度, 如果超过, 则认为是错误包, 会返回PACKET_ERR
	* @param maxLength, maximum buffer length, if exceeded, is considered an error package and returns PACKET_ERR
	* @return PACKET_TYPE
	*/
	PACKET_TYPE parseBufferOf1(vector<char> &buffer, uint8_t minLength, uint8_t maxLength);

	/**
	* 解析一个包头是2字节(字节序)的包, 把包体解析出来(解析后, 往后移动)
	* Parse a 2-byte (byte order) packet header and parse the package body (move back after parsing)
	* 注意: buffer只返回包体, 不包括头部的2个字节的长度
	* Note: Buffer only returns the package, not including the length of 2 bytes of the header
	* @param minLength, buffer最小长度, 如果小于, 则认为是错误包, 会返回PACKET_ERR
	* @param minLength, minimum buffer length, if less than, is considered an error package and returns PACKET_ERR
	* @param maxLength, buffer最大长度, 如果超过, 则认为是错误包, 会返回PACKET_ERR
	* @param maxLength, maximum buffer length, if exceeded, is considered an error package and returns PACKET_ERR
	* @return PACKET_TYPE
	*/
	PACKET_TYPE parseBufferOf2(vector<char> &buffer, uint16_t minLength, uint16_t maxLength);

	/**
	* 解析一个包头是4字节(字节序)的包, 把包体解析出来(解析后, 往后移动)
	* Parse a package whose header is a 4-byte (byte order) package and parse out the package body (move back after parsing)
	* 注意: buffer只返回包体, 不包括头部的4个字节的长度
	* Note: Buffer only returns the package, not including the length of 4 bytes of the header
	* @param minLength, buffer最小长度, 如果小于, 则认为是错误包, 会返回PACKET_ERR
	* @param minLength, minimum buffer length, if less than, is considered an error package and returns PACKET_ERR
	* @param maxLength, buffer最大长度, 如果超过, 则认为是错误包, 会返回PACKET_ERR
	* @param maxLength, maximum buffer length, if exceeded, is considered an error package and returns PACKET_ERR
	* @return PACKET_TYPE
	 */
	PACKET_TYPE parseBufferOf4(vector<char> &buffer, uint32_t minLength, uint32_t maxLength);

	/**
	 * 解析二进制包, 1字节长度+包体(iMinLength<包长<iMaxLength, 否则返回PACKET_ERR)
	 * Parse binary package, 1 byte length + package (iMinLength<package length<iMaxLength, otherwise return PACKET_ERR)
	 * 注意: out只返回包体, 不包括头部的1个字节的长度
	 * Note: out only returns the package, not including the length of one byte of the head
	 * @param in
	 * @param out
	 * @return
	 */
	template<uint8_t iMinLength, uint8_t iMaxLength>
	static TC_NetWorkBuffer::PACKET_TYPE parseBinary1(TC_NetWorkBuffer&in, vector<char> &out)
	{
		return in.parseBufferOf1(out, iMinLength, iMaxLength);
	}

	/**
	 * 解析二进制包, 2字节长度(字节序)+包体(iMinLength<包长<iMaxLength, 否则返回PACKET_ERR)
	 * Parse binary package, 2 byte length (byte order) + package (iMinLength<package length<iMaxLength, otherwise return PACKET_ERR)
	 * 注意: out只返回包体, 不包括头部的2个字节的长度
	 * Note: out returns only the package, not the length of 2 bytes of the header
	 * @param in
	 * @param out
	 * @return
	 */
	template<uint16_t iMinLength, uint16_t iMaxLength>
	static TC_NetWorkBuffer::PACKET_TYPE parseBinary2(TC_NetWorkBuffer&in, vector<char> &out)
	{
		return in.parseBufferOf2(out, iMinLength, iMaxLength);
	}

	/**
	 * 解析二进制包, 4字节长度(字节序)+包体(iMinLength<包长<iMaxLength, 否则返回PACKET_ERR)
	 * Parse binary package, 4 byte length (byte order) + package (iMinLength<package length<iMaxLength, otherwise return PACKET_ERR)
	 * 注意: out只返回包体, 不包括头部的4个字节的长度
	 * Note: out only returns the package, not including the length of 4 bytes of the head
	 * @param in
	 * @param out
	 * @return
	 */
	template<uint32_t iMinLength, uint32_t iMaxLength>
	static TC_NetWorkBuffer::PACKET_TYPE parseBinary4(TC_NetWorkBuffer&in, vector<char> &out)
	{
		return in.parseBufferOf4(out, iMinLength, iMaxLength);
	}

	/**
	 * http1
	 * @param in
	 * @param out
	 * @return
	 */
	static TC_NetWorkBuffer::PACKET_TYPE parseHttp(TC_NetWorkBuffer&in, vector<char> &out);

	/**
	 * echo
	 * @param in
	 * @param out
	 * @return
	 */
	static TC_NetWorkBuffer::PACKET_TYPE parseEcho(TC_NetWorkBuffer&in, vector<char> &out);

protected:

	template<typename Container>
	bool copyHeader(size_t len, Container& buffer) const;

	size_t getBuffers(char *buffer, size_t length) const;

	template<typename T>
	T getValue() const
	{
		if (_length < sizeof(T))
			return 0;

		T value;
		const auto& first = _first;
		if (first->length() >= sizeof(T))
			std::memcpy(&value, first->buffer(), sizeof(T));
		else
			getBuffers(reinterpret_cast<char*>(&value), sizeof(T));

		if (sizeof(T) == 2)
			return ntohs(value);
		if (sizeof(T) == 4)
			return ntohl(value);
		return value;
	}

	template<typename T>
	TC_NetWorkBuffer::PACKET_TYPE parseBuffer(vector<char> &buffer, T minLength, T maxLength)
	{
		if(getBufferLength() < sizeof(T))
		{
			return PACKET_LESS;
		}

		if(minLength < sizeof(T))
			minLength = sizeof(T);

		T length = getValue<T>();

		if(length < minLength || length > maxLength)
		{
			return PACKET_ERR;
		}

		if(getBufferLength() < length)
		{
			return PACKET_LESS;
		}

		//往后移动
		//move backward
		moveHeader(sizeof(T));

		//读取length长度的buffer
		//Read buffer of length length
		if(!getHeader(length - sizeof(T), buffer))
		{
			return PACKET_LESS;
		}

		moveHeader(length - sizeof(T));
		return PACKET_FULL;
	}

protected:
	/**
	 * 连接信息(不同的类里面不一样)
	 * Connection information (different within different classes)
	 */
	void*   _connection = NULL;

	/**
	 * contextData for use
	 */
	void*   _contextData = NULL;

	/**
	 * deconstruct contextData
	 */
	std::function<void(TC_NetWorkBuffer*)> _deconstruct;

	// A reserved but empty block still counts as a block. Only the second
	// and subsequent blocks need list nodes. A null first implies no tail.
	std::shared_ptr<Buffer> _first;
	std::list<std::shared_ptr<Buffer>> _remaining;

	void popFront();

	/**
	 * buffer剩余没解析的字节总数
	 * Total number of bytes left unresolved by buffer
	 */
	size_t _length = 0;

	/**
	 * 缺省的buffer, 作为第一个buff, 这样保证第一个buff不会被释放, 从而能复用空间, 避免经常性的new空间
	 */
	std::shared_ptr<Buffer> 	_defaultBuff;

private:
	friend class TC_HttpRequest;

	// Protocol state is optional. Keep its definition and allocation in tc_http.cpp.
	struct HttpProgress;
	static void destroyHttpProgress(HttpProgress *state);
	void resetHttpProgress();

	struct HttpDeleter
	{
		void operator()(HttpProgress *state) const { destroyHttpProgress(state); }
	};

	// A copy shares the original buffer blocks as before, but starts with an
	// empty parser cache. Never share mutable offsets between two queues.
	struct HttpCache
	{
		std::unique_ptr<HttpProgress, HttpDeleter> state;
		HttpCache() = default;
		HttpCache(const HttpCache &) {}
		HttpCache &operator=(const HttpCache &other)
		{
			if (this != &other) state.reset();
			return *this;
		}
	};
	HttpCache _http;
	buffer_iterator httpCursor(size_t offset) const;
	static void appendHttpBytes(std::string &out, buffer_iterator &cursor, size_t length);

};

}

