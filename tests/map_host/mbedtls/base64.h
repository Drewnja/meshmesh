// The binary upload and cache tests do not use the serial base64 transport.
inline int mbedtls_base64_encode(...){return -1;}
inline int mbedtls_base64_decode(...){return -1;}
