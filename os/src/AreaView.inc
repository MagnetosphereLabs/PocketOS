 if(r.areas.dialog){
  auto& a=r.areas;uint32_t dt=now-a.since;
  int lift=std::max(0,5-int(std::min(180u,dt)/30));
  bool wait=a.listed&&r.pending;
  if(a.dialog==Areas99::Label){
   int n=std::strlen(a.edit);
   snprintf(stat,sizeof stat,"%d / 16",n);title("Save area",stat);
   center(41,"Name this area",muted);
   s.surface(14,55+lift,212,38,9,rgb(0x103343),rgb(0x092237),blue);
   auto face=ui::width(a.edit,ui::Bold)<189?ui::Bold:ui::Mini;
   s.text(26,74+lift,a.edit,face,ice,187);
   if((dt/470)%2==0)s.box(std::min(215,28+ui::width(a.edit,face)),66+lift,2,16,green,1);
   foot(wait||a.submit?"Saving to microSD":"Enter  Save    Esc  Cancel");
  }else if(a.dialog==Areas99::Pick){
   title(a.saving?"Replace area":"Saved areas",a.listed?"microSD":"Reading");
   if(!a.listed){
    for(int i=0;i<3;i++)s.dot(106+14*i,67,2+int((dt/180)%3==unsigned(i)),blue);
   }else if(!a.occupied){
    center(56,"No saved areas",ice,true);center(84,"Start at a corner",muted);
   }else for(int i=0,line=0;i<4;i++){
    if(!(a.occupied&(1<<i)))continue;
    bool on=r.slot==i;int y=37+line++*22;
    if(on)s.surface(8,y-10,224,21,6,rgb(0x103343),rgb(0x092237),grid);
    s.dot(19+int(on)*lift,y,on?3:2,on?green:grid);
    char el[38];auto face=on?ui::Bold:ui::Body;
    if(ui::width(title99(r,i),face)>180)face=ui::Mini;
    s.text(31,y,ui::ellipsize(el,title99(r,i),face,180),face,on?ice:muted,180);
    if(on)s.text(217,y,">",ui::Mini,green,10,1);
   }
   foot(wait?"Opening area":a.saving?"Enter  Choose    Esc  Back":
      a.occupied?"Enter Open   D Delete   N New   Esc Back":"Enter  Map area    Esc  Back");
  }else if(a.dialog==Areas99::DeleteArea){
   title("Delete area","Confirm");
   center(39,"Delete this saved area?",ice);
   s.surface(18,51+lift,204,35,10,rgb(0x442b33),rgb(0x261f30),warm);
   center(69+lift,title99(r,r.slot),warm,ui::width(title99(r,r.slot),ui::Bold)<190);
   center(101,"This cannot be undone",muted);
   foot(wait||a.submit?"Deleting area":"Enter  Delete    Esc  Cancel");
  }else{
   bool fresh=a.dialog==Areas99::StartNew,save=a.dialog==Areas99::ReplaceArea;
   title(save?"Replace area":fresh?"New area":"Open area","Confirm");
   panel(fresh?"Discard unsaved changes?":save?"Replace saved area?":"Discard unsaved changes?",
     fresh?"Start a new map":title99(r,r.slot),fresh?"Stand at the first corner":
     save?"The old map will be replaced":"Opens the saved map");
   foot(wait?"Working...":"Enter  Confirm    Esc  Back");
  }
  return;
 }
