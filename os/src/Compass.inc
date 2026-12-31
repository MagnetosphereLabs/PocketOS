void compassTime(){
 const time_t stamp=time(nullptr);
 bearing::setTime(stamp,profile.zone,wall::valid(stamp)&&!wall::approximate);
}
void connectLocation(){
 bearing::connect([](void* b,size_t n){
    if(!persistent)return false;
    const size_t bytes=prefs.getBytesLength("compass1");
    if(!bytes)return false;
    if(bytes==n&&prefs.getBytes("compass1",b,n)==n)return true;

    std::memset(b,0,n);return true;
 },[](const void* b,size_t n){
    return persistent&&prefs.putBytes("compass1",b,n)==n;
 });
 compassTime();
}
void openAstronomy(){
 connectLocation();
 astro90::open(now,profile.full,profile.clock24);
}
void openCompass(){
 connectLocation();
 bearing::open();
}
void updateCompass(){
 compassTime();
 bearing::update(now);
}
