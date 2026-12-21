#pragma once
#include <zlib.h>
struct tinfl_decompressor {};
enum tinfl_status { TINFL_STATUS_DONE, TINFL_STATUS_FAILED };
inline void tinfl_init(tinfl_decompressor*){}
inline tinfl_status tinfl_decompress(tinfl_decompressor*,const uint8_t* src,size_t* n,uint8_t*,uint8_t* dst,size_t* len,int){
 uLongf size=*len;int rc=uncompress(dst,&size,src,*n);*len=size;
 return rc==Z_OK?TINFL_STATUS_DONE:TINFL_STATUS_FAILED;
}
#define TINFL_FLAG_PARSE_ZLIB_HEADER 1
#define TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF 2
