#pragma once
#include <cstdlib>
inline void esp_fill_random(void*d,size_t n){auto p=(unsigned char*)d;while(n--)*p++=rand();}
