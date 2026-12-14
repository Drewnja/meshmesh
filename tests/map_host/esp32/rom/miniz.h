struct tinfl_decompressor {};
enum tinfl_status { TINFL_STATUS_DONE, TINFL_STATUS_FAILED };
inline void tinfl_init(tinfl_decompressor*){}
inline tinfl_status tinfl_decompress(...){return TINFL_STATUS_FAILED;}
#define TINFL_FLAG_PARSE_ZLIB_HEADER 1
#define TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF 2
