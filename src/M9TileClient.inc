// Included by Internet.cpp and the deterministic HTTP body tests.
class TileClient:public HTTPClient {
 public:
  // Arduino's writeToStream() can wait forever on a connected, stalled
  // socket. Bound both silence and total body time, including chunk framing.
  int receive(Sink& sink) {
    if(!_client)return HTTPC_ERROR_NOT_CONNECTED;
    const uint32_t started=millis(),total=_tcpTimeout,idle=total/3;
    uint32_t last=started;
    auto readSome=[&](uint8_t* dst,size_t count)->int{
      for(;;){
        uint32_t now=millis();
        if(now-started>=total||now-last>=idle)return HTTPC_ERROR_READ_TIMEOUT;
        int n=_client->read(dst,min(size_t(8192),count));
        if(n>0){
          uint32_t received=millis();
          if(received-started>=total||received-last>=idle)return HTTPC_ERROR_READ_TIMEOUT;
          last=received;return n;
        }
        if(!_client->connected())return 0;
        delay(1);
      }
    };
    auto payload=[&](size_t count)->int{
      if(count>sink.capacity-sink.size)return HTTPC_ERROR_STREAM_WRITE;
      while(count){
        int n=readSome(sink.buffer+sink.size,count);
        if(n<=0)return n?n:HTTPC_ERROR_CONNECTION_LOST;
        count-=n;sink.size+=n;
      }
      return 0;
    };
    if(_transferEncoding==HTTPC_TE_IDENTITY){
      if(_size>=0){
        int rc=payload(_size);
        return rc?rc:int(sink.size);
      }
      // Only a peer close ends an unframed reply. When the buffer is
      // exactly full, probe one byte to distinguish EOF from overflow.
      while(sink.size<sink.capacity){
        int n=readSome(sink.buffer+sink.size,sink.capacity-sink.size);
        if(n<=0)return n?n:int(sink.size);
        sink.size+=n;
      }
      uint8_t extra;
      int n=readSome(&extra,1);
      return n>0?HTTPC_ERROR_STREAM_WRITE:n?n:int(sink.size);
    }
    if(_transferEncoding!=HTTPC_TE_CHUNKED||_size>=0)return HTTPC_ERROR_ENCODING;
    // Read framing without over-reading data belonging to the next chunk.
    char line[256];
    auto readLine=[&]()->int{
      for(size_t i=0;i<sizeof line;i++){
        int n=readSome((uint8_t*)line+i,1);
        if(n<=0)return n?n:HTTPC_ERROR_CONNECTION_LOST;
        if(line[i]=='\n'){
          if(!i||line[i-1]!='\r')return HTTPC_ERROR_ENCODING;
          return int(i-1);
        }
      }
      return HTTPC_ERROR_ENCODING;
    };
    for(;;){
      int len=readLine();
      if(len<0)return len;
      size_t count=0;int i=0;
      for(;i<len&&line[i]!=';';i++){
        char c=line[i];
        unsigned digit=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:16;
        if(digit>=16)return HTTPC_ERROR_ENCODING;
        if(count>sink.capacity/16)return HTTPC_ERROR_STREAM_WRITE;
        count=count*16+digit;
      }
      if(!i)return HTTPC_ERROR_ENCODING;
      if(!count){
        // Consume all trailers before allowing keep-alive reuse.
        int remaining=4096;
        do{
          len=readLine();
          if(len<0)return len;
          remaining-=len+2;
          if(remaining<0)return HTTPC_ERROR_ENCODING;
        }while(len);
        return int(sink.size);
      }
      int rc=payload(count);
      if(rc)return rc;
      len=readLine();
      if(len)return len<0?len:HTTPC_ERROR_ENCODING;
    }
  }
  // HTTPClient::begin() already checks for host changes, but a change
  // of port on the same host also needs a fresh connection.
  void prepare(){previousPort=_port;_base64Authorization="";}
  void checkPort(){if(previousPort&&previousPort!=_port&&_client)_client->stop();}
 private:
  uint16_t previousPort=0;
};
