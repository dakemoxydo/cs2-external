#include "features/grenades/preview_history.h"
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace Features::Grenade;
namespace {
void Require(bool condition,const char *message){if(!condition)throw std::runtime_error(message);}
Prediction Path(float endpoint) {
  Prediction p;p.end=EndReason::Fuse;p.points={{{0,0,64},0,false},{{endpoint,0,2},1.5f,true}};return p;
}
}
int main()try {
  using namespace std::chrono_literals;
  PreviewHistory history;PreviewHistory::Time now=std::chrono::steady_clock::now();
  Held held;held.valid=true;held.kind=Kind::HE;held.weapon=0x20000;held.pinPulled=true;
  auto preview=Path(100);
  history.Observe(held,true,&preview,now,4);
  Require(history.Live()&&history.ReleasedPaths().empty(),"Primed grenade has no live preview");
  for(int i=1;i<=200;++i) {
    now+=50ms;preview=Path(100+static_cast<float>(i));history.Observe(held,true,&preview,now,4);
  }
  Require(history.Live()&&history.Current().points.back().position.x==300,"Held trajectory expired or stopped following aim");
  now+=50ms;held.throwTime=15;
  history.Observe(held,true,nullptr,now,4);
  Require(!history.Live()&&history.ReleasedPaths().size()==1,"Throw did not retain the last preview");
  const auto expiry=history.ReleasedPaths()[0].expiresAt;
  Require(history.ReleasedPaths()[0].path.points.back().position.x==300,"Released line did not preserve release-time geometry");
  for(int i=0;i<5;++i)history.Observe(held,true,nullptr,now+50ms*i,4);
  Require(history.ReleasedPaths().size()==1,"Repeated throw-state samples duplicated the retained line");
  history.Observe({},true,nullptr,expiry-1ms,4);
  Require(history.ReleasedPaths().size()==1,"Released trajectory disappeared before its 4-second lifetime");
  history.Observe({},true,nullptr,expiry,4);Require(history.ReleasedPaths().empty(),"Expired retained trajectory stayed visible");
  history.Reset();held.throwTime=0;history.Observe(held,true,&preview,now,3);
  history.Observe({},false,nullptr,now+50ms,3);
  Require(history.Live()&&history.ReleasedPaths().empty(),"Failed active-weapon read fabricated a release");
  history.Observe({},true,nullptr,now+100ms,3);
  Require(history.ReleasedPaths().size()==1,"Confirmed disappearance after priming lost retained preview");
  Require(history.ReleasedPaths()[0].expiresAt==now+3100ms,"Minimum retention is not 3 seconds");
  history.Reset();history.Observe(held,true,&preview,now,5);held.pinPulled=false;
  history.Observe(held,true,nullptr,now+50ms,5);
  Require(history.ReleasedPaths().size()==1&&history.ReleasedPaths()[0].expiresAt==now+5050ms,"Maximum retention is not 5 seconds");
  history.Reset();Require(!history.Live()&&history.ReleasedPaths().empty(),"Map/disable reset retained old trajectories");
  std::cout<<"Grenade preview lifecycle: continuous hold, release freeze, 3/4/5-second retention, deduplication, read failure and reset passed\n";
  return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
