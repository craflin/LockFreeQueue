
#pragma once

#include <atomic>
#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

template <typename T> class LockFreeQueueCpp11
{
public:
  explicit LockFreeQueueCpp11(size_t capacity)
  {
    _capacityMask = capacity > 1 ? capacity - 1 : 1;
    for(size_t i = 1; i <= sizeof(size_t) * 4; i <<= 1)
      _capacityMask |= _capacityMask >> i;
    _capacity = _capacityMask + 1;

    _queue = new Node[_capacity];
    for(size_t i = 0; i < _capacity; ++i)
    {
      _queue[i].tail.store(i, std::memory_order_relaxed);
      _queue[i].head.store(static_cast<size_t>(-1), std::memory_order_relaxed);
    }

    _tail.store(0, std::memory_order_relaxed);
    _head.store(0, std::memory_order_relaxed);
  }

  ~LockFreeQueueCpp11()
  {
    if(!std::is_trivially_destructible<T>::value)
    {
      size_t head = _head.load(std::memory_order_relaxed);
      size_t tail = _tail.load(std::memory_order_relaxed);
      for(size_t i = head; i != tail; ++i)
        reinterpret_cast<T*>(&_queue[i & _capacityMask].storage)->~T();
    }

    delete [] _queue;
  }

  size_t capacity() const {return _capacity;}

  size_t size() const
  {
    size_t head = _head.load(std::memory_order_acquire);
    return _tail.load(std::memory_order_relaxed) - head;
  }

  bool push(const T& data)
  {
    return emplace(data);
  }

  bool push(T&& data)
  {
    return emplace(std::move(data));
  }

  bool pop(T& result)
  {
    Node* node;
    size_t head = _head.load(std::memory_order_relaxed);
    for(;;)
    {
      node = &_queue[head & _capacityMask];
      size_t nodeHead = node->head.load(std::memory_order_acquire);
      std::ptrdiff_t diff = static_cast<std::ptrdiff_t>(nodeHead - head);
      if(diff == 0)
      {
        if(_head.compare_exchange_weak(head, head + 1, std::memory_order_relaxed))
          break;
      }
      else if(diff < 0)
        return false;
      else
        head = _head.load(std::memory_order_relaxed);
    }
    T* data = reinterpret_cast<T*>(&node->storage);
    result = std::move(*data);
    data->~T();
    node->tail.store(head + _capacity, std::memory_order_release);
    return true;
  }

private:
  template <typename U>
  bool emplace(U&& data)
  {
    Node* node;
    size_t tail = _tail.load(std::memory_order_relaxed);
    for(;;)
    {
      node = &_queue[tail & _capacityMask];
      size_t nodeTail = node->tail.load(std::memory_order_acquire);
      std::ptrdiff_t diff = static_cast<std::ptrdiff_t>(nodeTail - tail);
      if(diff == 0)
      {
        if(_tail.compare_exchange_weak(tail, tail + 1, std::memory_order_relaxed))
          break;
      }
      else if(diff < 0)
        return false;
      else
        tail = _tail.load(std::memory_order_relaxed);
    }
    new (&node->storage) T(std::forward<U>(data));
    node->head.store(tail, std::memory_order_release);
    return true;
  }

  struct Node
  {
    alignas(T) unsigned char storage[sizeof(T)];
    std::atomic<size_t> tail;
    std::atomic<size_t> head;
  };

private:
  size_t _capacityMask;
  Node* _queue;
  size_t _capacity;
  alignas(64) std::atomic<size_t> _tail;
  alignas(64) std::atomic<size_t> _head;
};
