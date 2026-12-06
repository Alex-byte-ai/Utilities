#pragma once

#include <memory>
#include <vector>

#include "Basic.h"

class BufferBase
{
protected:
    size_t dataLength = 0, bufferLength = 0;
    std::shared_ptr<void> data;
    void *pointer = nullptr;
public:
    BufferBase() = default;
    virtual ~BufferBase() = default;

    size_t length() const
    {
        return dataLength;
    }

    size_t store() const
    {
        return bufferLength;
    }

    template<typename T>
    friend class Buffer;
};

template<typename T>
class Buffer : public BufferBase
{
private:
    using Self = Buffer<T>;
    using Parent = BufferBase;
public:
    Buffer() : Parent()
    {}

    virtual ~Buffer()
    {}

    Buffer( size_t n ) : Parent()
    {
        reset( n );
    }

    Buffer( const BufferBase &other ) : Parent()
    {
        Parent::dataLength = other.dataLength;
        Parent::bufferLength = other.bufferLength;
        Parent::data = other.data;
        Parent::pointer = other.pointer;
    }

    Buffer( const Self &other ) : Buffer( ( const BufferBase & )other )
    {}

    Buffer( BufferBase &&other ) : Parent()
    {
        Parent::dataLength = other.dataLength;
        Parent::bufferLength = other.bufferLength;
        Parent::data = std::move( other.data );
        Parent::pointer = other.pointer;
    }

    Buffer( Self &&other ) : Buffer( ( BufferBase && )other )
    {}

    Self &operator=( const BufferBase &other )
    {
        if( this == &other )
            return *this;

        if( Self::data )
        {
            Self::dataLength = other.dataLength;
            if( Self::bufferLength < other.length() )
            {
                reset( count() );
                Self::dataLength = other.dataLength;
            }

            copy( Self::pointer, other.pointer, Self::dataLength );
            return *this;
        }

        Self::dataLength = Min( Self::bufferLength, other.dataLength );
        copy( Self::pointer, other.pointer, Self::dataLength );
        return *this;
    }

    Self &operator=( const Self &other )
    {
        return *this = ( const BufferBase & )other;
    }

    Self &operator=( BufferBase &&other )
    {
        if( this == &other )
            return *this;

        Parent::dataLength = other.dataLength;
        Parent::bufferLength = other.bufferLength;
        Parent::data = std::move( other.data );
        Parent::pointer = other.pointer;
        return *this;
    }

    Self &operator=( Self &&other )
    {
        return *this = ( BufferBase && )other;
    }

    size_t count() const
    {
        return dataLength / sizeof( T ) + ( dataLength % sizeof( T ) > 0 );
    }

    T *operator[]( size_t i )
    {
        if( ( i + 1 ) * sizeof( T ) <= dataLength )
            return ( T * )pointer + i;
        return nullptr;
    }

    const T *operator[]( size_t i ) const
    {
        if( ( i + 1 ) * sizeof( T ) <= dataLength )
            return ( const T * )pointer + i;
        return nullptr;
    }

    void reset( size_t n )
    {
        Self::dataLength = Self::bufferLength = n * sizeof( T );
        if( n > 0 )
        {
            auto allocate = std::make_shared<std::vector<std::conditional_t<std::is_same_v<T, bool>, uint8_t, T>>>( n );
            Self::data = allocate;
            Self::pointer = allocate.get()->data();
            clear( Self::pointer, Self::bufferLength );
        }
        else
        {
            Self::data = nullptr;
            Self::pointer = nullptr;
        }
    }
};
