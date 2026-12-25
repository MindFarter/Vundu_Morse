#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <map>
#include <string>
#include <vector>
struct String { std::string s; void trim(){ while(!s.empty()&&(s.back()=='\r'||s.back()=='\n'||s.back()==' ')) s.pop_back(); } const char* c_str() const {return s.c_str();} };
