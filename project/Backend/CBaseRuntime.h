#pragma once

#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cbase
{
template <typename... Values>
void print(Values&&... values)
{
    (std::cout << ... << std::forward<Values>(values));
    std::cout << '\n';
}
}

namespace cbase
{
namespace detail
{
template <typename T>
struct ArrayStorage
{
    static std::vector<std::vector<T>>& Values()
    {
        static std::vector<std::vector<T>> values;
        return values;
    }

    static std::vector<T>& Get(int handle)
    {
        auto& arrays = Values();
        if (handle < 0 || static_cast<std::size_t>(handle) >= arrays.size())
        {
            throw std::out_of_range("CBase array handle is invalid");
        }
        return arrays[static_cast<std::size_t>(handle)];
    }

    static int Create()
    {
        auto& arrays = Values();
        if (arrays.size() >= static_cast<std::size_t>(std::numeric_limits<int>::max()))
        {
            throw std::length_error("CBase array handle limit reached");
        }
        arrays.emplace_back();
        return static_cast<int>(arrays.size() - 1);
    }
};

template <typename Value>
struct MapStorage
{
    static std::vector<std::unordered_map<std::string, Value>>& Values()
    {
        static std::vector<std::unordered_map<std::string, Value>> values;
        return values;
    }

    static std::unordered_map<std::string, Value>& Get(int handle)
    {
        auto& maps = Values();
        if (handle < 0 || static_cast<std::size_t>(handle) >= maps.size())
        {
            throw std::out_of_range("CBase map handle is invalid");
        }
        return maps[static_cast<std::size_t>(handle)];
    }

    static int Create()
    {
        auto& maps = Values();
        if (maps.size() >= static_cast<std::size_t>(std::numeric_limits<int>::max()))
        {
            throw std::length_error("CBase map handle limit reached");
        }
        maps.emplace_back();
        return static_cast<int>(maps.size() - 1);
    }
};
}
}

inline int cbase_array_int_create()
{
    return cbase::detail::ArrayStorage<int>::Create();
}

inline void cbase_array_int_push(int array, int value)
{
    cbase::detail::ArrayStorage<int>::Get(array).push_back(value);
}

inline int cbase_array_int_get(int array, int index)
{
    if (index < 0)
    {
        throw std::out_of_range("CBase array index is negative");
    }
    return cbase::detail::ArrayStorage<int>::Get(array).at(static_cast<std::size_t>(index));
}

inline void cbase_array_int_set(int array, int index, int value)
{
    if (index < 0)
    {
        throw std::out_of_range("CBase array index is negative");
    }
    cbase::detail::ArrayStorage<int>::Get(array).at(static_cast<std::size_t>(index)) = value;
}

inline int cbase_array_int_length(int array)
{
    const std::size_t size = cbase::detail::ArrayStorage<int>::Get(array).size();
    if (size > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw std::length_error("CBase array is too large");
    }
    return static_cast<int>(size);
}

inline int cbase_array_string_create()
{
    return cbase::detail::ArrayStorage<std::string>::Create();
}

inline void cbase_array_string_push(int array, const std::string& value)
{
    cbase::detail::ArrayStorage<std::string>::Get(array).push_back(value);
}

inline std::string cbase_array_string_get(int array, int index)
{
    if (index < 0)
    {
        throw std::out_of_range("CBase array index is negative");
    }
    return cbase::detail::ArrayStorage<std::string>::Get(array).at(static_cast<std::size_t>(index));
}

inline void cbase_array_string_set(int array, int index, const std::string& value)
{
    if (index < 0)
    {
        throw std::out_of_range("CBase array index is negative");
    }
    cbase::detail::ArrayStorage<std::string>::Get(array).at(static_cast<std::size_t>(index)) = value;
}

inline int cbase_array_string_length(int array)
{
    const std::size_t size = cbase::detail::ArrayStorage<std::string>::Get(array).size();
    if (size > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw std::length_error("CBase array is too large");
    }
    return static_cast<int>(size);
}

inline int cbase_int_array_create()
{
    return cbase_array_int_create();
}

inline void cbase_int_array_push(int array, int value)
{
    cbase_array_int_push(array, value);
}

inline int cbase_int_array_get(int array, int index)
{
    return cbase_array_int_get(array, index);
}

inline void cbase_int_array_set(int array, int index, int value)
{
    cbase_array_int_set(array, index, value);
}

inline int cbase_int_array_length(int array)
{
    return cbase_array_int_length(array);
}

inline int cbase_string_array_create()
{
    return cbase_array_string_create();
}

inline void cbase_string_array_push(int array, const std::string& value)
{
    cbase_array_string_push(array, value);
}

inline std::string cbase_string_array_get(int array, int index)
{
    return cbase_array_string_get(array, index);
}

inline void cbase_string_array_set(int array, int index, const std::string& value)
{
    cbase_array_string_set(array, index, value);
}

inline int cbase_string_array_length(int array)
{
    return cbase_array_string_length(array);
}

inline int cbase_string_length(const std::string& value)
{
    if (value.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
    {
        throw std::length_error("CBase string is too large");
    }
    return static_cast<int>(value.size());
}

inline char cbase_string_at(const std::string& value, int index)
{
    if (index < 0)
    {
        throw std::out_of_range("CBase string index is negative");
    }
    return value.at(static_cast<std::size_t>(index));
}

inline std::string cbase_string_slice(const std::string& value, int start, int count)
{
    if (start < 0 || count < 0)
    {
        throw std::out_of_range("CBase string slice has a negative range");
    }
    const std::size_t offset = static_cast<std::size_t>(start);
    const std::size_t length = static_cast<std::size_t>(count);
    if (offset > value.size() || length > value.size() - offset)
    {
        throw std::out_of_range("CBase string slice is outside the string");
    }
    return value.substr(offset, length);
}

inline std::string cbase_string_concat(const std::string& left, const std::string& right)
{
    return left + right;
}

inline int cbase_map_string_int_create()
{
    return cbase::detail::MapStorage<int>::Create();
}

inline void cbase_map_string_int_set(int map, const std::string& key, int value)
{
    cbase::detail::MapStorage<int>::Get(map)[key] = value;
}

inline bool cbase_map_string_int_contains(int map, const std::string& key)
{
    auto& values = cbase::detail::MapStorage<int>::Get(map);
    return values.find(key) != values.end();
}

inline int cbase_map_string_int_get(int map, const std::string& key)
{
    auto& values = cbase::detail::MapStorage<int>::Get(map);
    const auto found = values.find(key);
    if (found == values.end())
    {
        throw std::out_of_range("CBase map key was not found");
    }
    return found->second;
}

inline int cbase_map_string_string_create()
{
    return cbase::detail::MapStorage<std::string>::Create();
}

inline void cbase_map_string_string_set(int map,
                                        const std::string& key,
                                        const std::string& value)
{
    cbase::detail::MapStorage<std::string>::Get(map)[key] = value;
}

inline bool cbase_map_string_string_contains(int map, const std::string& key)
{
    auto& values = cbase::detail::MapStorage<std::string>::Get(map);
    return values.find(key) != values.end();
}

inline std::string cbase_map_string_string_get(int map, const std::string& key)
{
    auto& values = cbase::detail::MapStorage<std::string>::Get(map);
    const auto found = values.find(key);
    if (found == values.end())
    {
        throw std::out_of_range("CBase map key was not found");
    }
    return found->second;
}

inline int cbase_string_int_map_create()
{
    return cbase_map_string_int_create();
}

inline void cbase_string_int_map_set(int map, const std::string& key, int value)
{
    cbase_map_string_int_set(map, key, value);
}

inline bool cbase_string_int_map_contains(int map, const std::string& key)
{
    return cbase_map_string_int_contains(map, key);
}

inline int cbase_string_int_map_get(int map, const std::string& key)
{
    return cbase_map_string_int_get(map, key);
}

inline int cbase_string_map_create()
{
    return cbase_map_string_string_create();
}

inline void cbase_string_map_set(int map,
                                 const std::string& key,
                                 const std::string& value)
{
    cbase_map_string_string_set(map, key, value);
}

inline bool cbase_string_map_contains(int map, const std::string& key)
{
    return cbase_map_string_string_contains(map, key);
}

inline std::string cbase_string_map_get(int map, const std::string& key)
{
    return cbase_map_string_string_get(map, key);
}
