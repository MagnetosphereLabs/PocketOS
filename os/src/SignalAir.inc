static void airView(Scene& c){
 auto& s=*live;const auto& h=s.view.air;
 const bool wifi=s.mode==Packets;
 const auto ink=tint(c);char a[40],b[40];
 const bool off=!radioOn(),busy=waiting();
 if(!s.hold&&(off||busy||!h.listening||!h.count)){
  header(c,titles[s.mode],wifi?"Channel":"Passive",ink);
  const bool enable=off&&!busy;
  waitView(c,enable?(wifi?"Wi-Fi is off":"Bluetooth is off"):
    busy?"Waiting for radio":s.failed?"Radio busy":"Listening",
    enable?"Enter   Enable for Signal Lab":s.failed?"Retrying automatically":
    wifi?"All frames on this channel":"Nearby advertisement reports",!enable);
  footer(c,wifi?"7    Wi-Fi":"8    Bluetooth LE","Tab   Options",ink);return;
 }
 if(wifi)snprintf(a,sizeof a,"Ch %d",h.channel);
 else if(h.last.levels)snprintf(a,sizeof a,"%d dBm",h.last.mean());
 else strcpy(a,"Passive");
 header(c,titles[s.mode],s.hold?"Hold":a,ink);
 const int n=h.count,cap=windows[s.index[s.mode]],k=n-1-s.cursor;
 int top=1;
 for(int i=0;i<n;i++)top=std::max(top,int(h.rates[i]));
 snprintf(a,sizeof a,"%u",h.rates[k]);
 c.text(9,41,a,Bold,c.fg,53);
 c.text(15+width(a,Bold),42,wifi?"frames / s":"reports / s",Mini,ink,81);
 if(s.hold)snprintf(b,sizeof b,"-%d s",s.cursor);
 else if(h.peak)snprintf(b,sizeof b,"Peak   %d",top);
 else snprintf(b,sizeof b,"%.1f kB/s",h.last.bytes/1000.);
 c.text(231,42,b,Mini,c.muted,89,2);
 c.box(9,89,222,1,edge);
 if(s.option[s.mode])c.box(9,70,222,1,edge);
 int stride=cap==60?2:1;
 for(int i=0;i<n;i+=stride){
  int j=std::min(n,i+stride);
  int v=std::max(h.rates[i],h.rates[j-1]);
  const int left=9+222*(cap-n+i)/cap,right=9+222*(cap-n+j)/cap;
  int height=std::max(2,35*v/top);
  c.box(left,89-height,std::max(2,right-left-2),height,1<=v?ink:edge,1);
 }
 if(s.hold){
  c.box(9+222*(cap-s.cursor-1)/cap,53,2,39,warm);
  c.text(120,103,"Up / Down   Inspect     Enter   Live",Mini,c.muted,222,1);
 }else{
  const char* labels[3]={wifi?"Data":"Strong",wifi?"Mgmt":"Mid",wifi?"Ctrl":"Weak"};
  for(int i=0;i<3;i++){
   auto total=h.last.total();
   if(total)snprintf(a,sizeof a,"%s %u%%",labels[i],unsigned((100*h.last.mix[i]+total/2)/total));
   else snprintf(a,sizeof a,"%s --",labels[i]);
   c.text(9+i*74,103,a,Mini,c.fg,74);
  }
 }
 snprintf(a,sizeof a,"%d s   %s",cap,wifi?"Wi-Fi":"BLE");
 if(!s.hold&&h.last.levels){
  snprintf(a,sizeof a,"%d/%d dBm",h.last.low,h.last.high);
  if(width(a,Mini)>216-width("Enter   Hold   Tab   Options",Mini))
   snprintf(a,sizeof a,"%d dB span",int(h.last.high-h.last.low));
 }
 footer(c,a,s.hold?"Tab   Options":"Enter   Hold   Tab   Options",ink);
}
