namespace link94 {
struct Packet{
 uint32_t ms;
 uint8_t format;
 bool invalid;
 int8_t iq[128];
 int8_t dbm;
};
struct Inbox{
 Packet slots[8];
 uint8_t mac[6],channel,head,count,selected;
 uint32_t last;
 bool acquire;
 bool pop(Packet&);
};
struct Reading{
 uint32_t identity,gateway;
 int8_t db;
 uint8_t channel,mac[6];
};
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static Inbox* owner=nullptr;
static void receive(void*,wifi_csi_info_t* c){
 if(!c||!c->buf||c->len<128||c->rx_ctrl.rx_state||c->rx_ctrl.sig_mode>1||
    c->rx_ctrl.secondary_channel>2||(c->rx_ctrl.cwb&&!c->rx_ctrl.secondary_channel))return;
 uint32_t t=millis();
 const uint8_t kind=1+c->rx_ctrl.secondary_channel+4*c->rx_ctrl.cwb;
 portENTER_CRITICAL(&mux);
 auto q=owner;
 if(q&&q->acquire&&c->rx_ctrl.channel==q->channel){

  memcpy(q->mac,c->mac,6);q->acquire=false;
 }
 if(q&&(!q->selected||q->selected==kind)&&q->count<8&&c->rx_ctrl.channel==q->channel&&!memcmp(c->mac,q->mac,6)&&t-q->last>=6){
  auto& p=q->slots[(q->head+q->count)&7];
  p.ms=q->last=t;
  p.invalid=c->first_word_invalid;

  p.format=kind;p.dbm=c->rx_ctrl.rssi;
  memcpy(p.iq,c->buf,sizeof p.iq);
  ++q->count;
 }
 portEXIT_CRITICAL(&mux);
}
bool Inbox::pop(Packet& p){
 portENTER_CRITICAL(&mux);
 bool ok=count;
 if(ok){p=slots[head];head=(head+1)&7;--count;}
 portEXIT_CRITICAL(&mux);
 return ok;
}
static Reading read(){
 Reading r{};
 if(!linked||!wifiOn||joining)return r;
 wifi_ap_record_t ap{};
 auto* iface=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
 esp_netif_ip_info_t ip{};
 if(!iface||esp_wifi_sta_get_ap_info(&ap)!=ESP_OK||
    esp_netif_get_ip_info(iface,&ip)!=ESP_OK||!ip.ip.addr)return r;
 if((ip.ip.addr&ip.netmask.addr)==(ip.gw.addr&ip.netmask.addr)&&ip.ip.addr!=ip.gw.addr&&
    (ntohl(ip.gw.addr)>>24)<224&&ip.netmask.addr)r.gateway=ip.gw.addr;
 r.identity=2166136261u;
 memcpy(r.mac,ap.bssid,6);
 for(uint8_t b:r.mac)r.identity=(r.identity^b)*16777619u;
 r.channel=ap.primary;
 r.identity=((r.identity^ap.primary)*16777619u^ap.second)*16777619u;
 if(!r.identity)r.identity=1;
 r.db=ap.rssi<0?ap.rssi:-128;
 return r;
}
static void choose(Inbox& inbox,uint8_t layout){
 portENTER_CRITICAL(&mux);
 inbox.selected=layout;
 portEXIT_CRITICAL(&mux);
}
struct Capture{
 bool attached=false;
 wifi_ps_type_t original=WIFI_PS_NONE;
 bool restore=false;
 bool start(Inbox& q,const Reading& r){
  q.channel=r.channel;memcpy(q.mac,r.mac,6);
  q.acquire=!r.identity;
  if(q.acquire)q.selected=0;
  q.last=0;q.head=q.count=0;
  wifi_csi_config_t config{};
  config.lltf_en=true;
  if(esp_wifi_set_csi_rx_cb(receive,nullptr)!=ESP_OK)return false;
  if(esp_wifi_set_csi_config(&config)!=ESP_OK||esp_wifi_set_csi(true)!=ESP_OK){
   esp_wifi_set_csi_rx_cb(nullptr,nullptr);return false;
  }

  restore=esp_wifi_get_ps(&original)==ESP_OK&&original!=WIFI_PS_NONE&&
          esp_wifi_set_ps(WIFI_PS_NONE)==ESP_OK;
  portENTER_CRITICAL(&mux);
  owner=&q;
  portEXIT_CRITICAL(&mux);
  return attached=true;
 }
 void stop(){
  if(!attached)return;
  portENTER_CRITICAL(&mux);
  if(owner)memset(owner->mac,0,sizeof owner->mac);
  owner=nullptr;
  portEXIT_CRITICAL(&mux);
  esp_wifi_set_csi(false);
  esp_wifi_set_csi_rx_cb(nullptr,nullptr);
  if(restore)esp_wifi_set_ps(original);
  restore=false;
  attached=false;
 }
};

struct Echo{
 int fd=-1;
 uint32_t sent=0,polled=0,retry=0;
 uint16_t tag=0,sequence=0;
 bool pending=false,failed=false;
 void stop(){
  if(fd>=0)lwip_close(fd);
  fd=-1;pending=failed=false;
 }
 static uint16_t checksum(const uint8_t* p,int n){
  uint32_t sum=0;
  for(int i=0;i<n;i+=2)sum+=(unsigned(p[i])<<8)+p[i+1];
  while(sum>>16)sum=(sum&65535)+(sum>>16);
  return uint16_t(~sum);
 }
 bool match(const uint8_t* a,int n)const{
  if(n<32||(a[0]>>4)!=4||a[9]!=1)return false;
  int i=(a[0]&15)*4;
  if(i<20||i+12!=n)return false;
  auto p=a+i;
  return !p[0]&&!p[1]&&checksum(p,12)==0&&((p[4]<<8)|p[5])==tag&&
    ((p[6]<<8)|p[7])==sequence&&p[8]==uint8_t(sent>>24)&&p[9]==uint8_t(sent>>16)&&
    p[10]==uint8_t(sent>>8)&&p[11]==uint8_t(sent);
 }

 int step(uint32_t t,uint32_t gateway,bool test){
  if(!gateway||(failed&&t-retry<2000))return -1;
  sockaddr_in dest{};
  dest.sin_family=AF_INET;dest.sin_port=0;dest.sin_addr.s_addr=gateway;
  if(fd<0){
   fd=lwip_socket(AF_INET,SOCK_RAW,IPPROTO_ICMP);
   int limit=256,ttl=1;
   if(fd<0||lwip_fcntl(fd,F_SETFL,O_NONBLOCK)<0||
      lwip_setsockopt(fd,SOL_SOCKET,SO_RCVBUF,&limit,sizeof limit)!=0||
      lwip_setsockopt(fd,IPPROTO_IP,IP_TTL,&ttl,sizeof ttl)!=0){
    stop();failed=true;retry=t;return -2;
   }
   tag=uint16_t(esp_random());sent=t-500;failed=false;
  }
  if(t-polled>=uint32_t(test?2:12)){
   polled=t;
   for(int i=0;i<4;++i){
    uint8_t reply[80];sockaddr_in from{};socklen_t len=sizeof from;
    int n=lwip_recvfrom(fd,reply,sizeof reply,MSG_DONTWAIT,(sockaddr*)&from,&len);
    if(n<=0)break;
    if(test&&pending&&from.sin_addr.s_addr==gateway&&match(reply,n)){
     pending=false;
     return t-sent>=500?65535:int(t-sent);
    }
   }
  }
  if(t-sent>=uint32_t(test?500:32)){
   if(test&&pending){pending=false;return 65535;}
   ++sequence;
   uint8_t msg[]={8,0,0,0,uint8_t(tag>>8),uint8_t(tag),uint8_t(sequence>>8),uint8_t(sequence),
      uint8_t(t>>24),uint8_t(t>>16),uint8_t(t>>8),uint8_t(t)};
   uint16_t sum=checksum(msg,sizeof msg);
   msg[2]=uint8_t(sum>>8);msg[3]=uint8_t(sum);sent=t;
   if(lwip_sendto(fd,msg,sizeof msg,0,(sockaddr*)&dest,sizeof dest)!=sizeof msg){
    stop();failed=true;retry=t;return -2;
   }
   pending=test;
  }
  return -1;
 }
};
}
