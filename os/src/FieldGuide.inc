case Traverse:{
 const bool link=m.matches(identity(),format());
 title("Through the middle",link?"CSI live":"Wi-Fi");
 s.surface(14,38,92,64,5,ui::rgb(0x102b3c),ui::rgb(0x0b1c30),grid);

 for(int i=1;i<10;i++)s.dot(20+8*i,45+5*i,1,grid);
 s.dot(20,45,3,green);
 int u=age%1850;
 s.dot(20+80*u/1850,45+50*u/1850,3,blue);
 s.arc(100,95,6+int((age/150)%3),1,0,360,blue);
 s.dot(100,95,3,ice);
 s.text(172,46,"Cross to the",ui::Bold,ice,124,1);
 s.text(172,66,"far corner",ui::Bold,green,124,1);
 snprintf(buf,sizeof buf,"%lu samples",(unsigned long)r.atlas.frames);
 s.text(172,92,link?buf:"Check Wi-Fi",ui::Mini,link?muted:warm,124,1);
 foot("Enter at corner    Space  Skip");break;
}
