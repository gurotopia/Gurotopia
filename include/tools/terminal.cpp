#include "terminal.hpp"

#include <cstring>

void print(const void *__restrict__ _Str, FILE *__restrict__ _File)
{
    std::fwrite(_Str, sizeof(char), std::strlen((const char*)_Str), _File);
    
    std::fwrite("\n", sizeof(char), sizeof('\n'), _File);
    std::fflush(_File);
}
