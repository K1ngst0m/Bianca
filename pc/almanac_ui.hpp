#pragma once
#include "almanac.hpp"
#include "title.hpp"

namespace almanac {
namespace L = books::labels;
struct Reader {
    Page data;
    std::vector<unsigned> rows;
    int tab{}, focus{}, x{}, y{}, w{}, pitch{};
    bool filter{};
    void change(int direction = 0) {
        tab = (tab + direction + 3) % 3;
        if (direction) filter = false;
        focus = 0;
        rows.clear();
        if (tab == 0) {
            for (unsigned i=0; i<data.creatures.size(); ++i)
                if (!filter || data.creatures[i].owned) rows.push_back(i);
        } else {
            for (unsigned i=0; i<data.regions.size(); ++i) {
                const auto &v = data.regions[i];
                if (tab == 2 && !v.opened && !v.remaining && !v.conditional) continue;
                if (!filter || (tab == 1 ? v.realm >= 0 : v.remaining != 0)) rows.push_back(i);
            }
        }
    }
    void open() {
        std::lock_guard guard(lock);
        data = std::move(snapshot);
        tab = 0;
        filter = false;
        change();
    }
    void move(int d) {
        if (!rows.empty()) focus = (focus+d+int(rows.size()))%int(rows.size());
    }
    int start() const { return focus/8*8; }
    void click(int px,int py) {
        if (!pitch || px < x || px >= x+w) return;
        if (py < y && py >= y-2*pitch) {
            int choice = 3*(px-x)/w;
            change(choice-tab);
        } else if (py>=y && py<y+8*pitch) {
            int index = start()+(py-y)/pitch;
            if (index < int(rows.size())) focus = index;
        } else if (py >= y+8*pitch) {
            filter = !filter;
            change();
        }
    }
    template<class DrawName>
    void draw(const books::Grid &g,quickmenu::Picture &out,unsigned ticks,DrawName name) {
        auto &font = books::commands;
        if (!font.loaded) font.read();
        auto px = [&](int n) {return g.px(n);};
        w=px(1080);
        x=(g.w-w)/2;
        pitch=px(45);
        y=g.h/2-px(216);
        out.x=x-px(16);
        out.y=y-px(94);
        out.width=w+2*px(16);
        out.height=px(624);
        out.rgba.assign(size_t(out.width)*out.height,0);
        auto ink=font.window(out,true);
        auto label = [&](L::Id id,int cx,int cy,int width,std::string value={},int shade=255,int size=0) {
            float n = font.measure(id,value);
            int unit = std::max(1,std::min(size ? size : g.font,int(width/std::max(.1f,n))));
            font.text(ink,id,cx-int(n*unit/2),cy,unit,shade,value);
        };
        constexpr L::Id names[]{L::creatures,L::regionsMet,L::chestList};
        for (int i=0;i<3;i++) {
            int left=x+i*w/3;
            ink.frame(left,y-px(85),w/3-px(4),px(65),g.scale);
            label(names[i],left+w/6,y-px(53),w/3-px(35),{},i==tab?255:155);
        }
        int split=x+px(464), end=x+w;
        auto pos=[&](int i){return y+i*pitch+pitch/2;};
        ink.frame(x,y-px(15),split-x-px(4),8*pitch+px(30),g.scale);
        ink.frame(split,y-px(15),end-split,8*pitch+px(30),g.scale);
        if (rows.empty()) label(L::noneSeen,x+(split-x)/2,pos(3),split-x-px(46));
        for (int i=start();i<std::min(start()+8,int(rows.size()));++i) {
            auto id=rows[i];
            const auto &key=tab ? data.regions[id].name : data.creatures[id].name;
            int cy=pos(i-start());
            if (i==focus) ink.pointer(x+px(38),font.cursor.move(117+tab,cy,pitch,ticks),g.scale,true,ticks);
            name(ink,key.c_str(),x+px(65),cy,split-x-px(93),g.font);
        }
        auto number = [&](L::Id key,int row,unsigned n,std::string suffix={}) {
            label(key,split+px(177),pos(row),px(308));
            label(L::ascii,end-px(136),pos(row),px(217),std::to_string(n)+suffix);
        };
        if (!data.valid || (tab==2 && !data.indexed) || (!tab && filter && !data.recruited)) label(L::logUnavailable,(end+split)/2,pos(3),end-split-px(42));
        else if (!rows.empty()) {
            auto id=rows[focus];
            if (tab) {
                const auto &p=data.regions[id];
                name(ink,p.name.c_str(),split+px(47),pos(0),end-split-px(94),g.font);
                if (tab == 1) {
                    if (p.realm >= 0) {
                        // Occupancy only. Raw marker coordinates use a separate
                        // projection and are not locations in this bit field.
                        int cell=std::max(2,px(15)),gap=std::max(1,px(2));
                        int left=split+px(37), top=pos(4)-8*cell;
                        for (int k=0;k<256;++k) {
                            bool seen=data.explored[p.realm][k/8] & (1u<<(k%8));
                            for (int dy=0;dy<cell-gap;++dy)
                                for (int dx=0;dx<cell-gap;++dx)
                                    ink.dot(left+(k%16)*cell+dx,top+(k/16)*cell+dy,
                                            seen ? 232 : 58,seen ? 193 : 60,seen ? 119 : 64);
                        }
                        label(L::revealedMap,end-px(164),pos(3),px(281));
                        label(L::onMap,end-px(164),pos(5),px(281),{},204);
                    } else label(L::regionsMet,(end+split)/2,pos(4),px(445));
                } else {
                    number(L::boxesFound,2,p.opened);
                    number(L::boxesLeft,3,p.remaining);
                    number(L::boxesSpecial,4,p.conditional);
                    number(L::trapsFound,5,p.traps);
                }
            } else {
                const auto &m=data.creatures[id];
                auto pair=[&](int i,const char *a,unsigned v,const char *b,unsigned u){
                    label(L::ascii,split+px(150),pos(i),px(247),std::string(a)+" "+std::to_string(v));
                    label(L::ascii,end-px(150),pos(i),px(247),std::string(b)+" "+std::to_string(u));
                };
                pair(0,"HP",m.hp,"MP",m.mp);
                pair(1,"EXP",m.experience,"G",m.gold);
                number(L::attackPower,2,m.attack);
                number(L::guardPower,3,m.defence);
                number(L::agilityStat,4,m.agility);
                if (!m.drop.empty()) name(ink,m.drop.c_str(),split+px(35),pos(5),px(325),g.font);
                else label(L::lootOdds,split+px(177),pos(5),px(275));
                auto odds=[](unsigned n){return n ? "1/"+std::to_string(n) : "-";};
                label(L::ascii,end-px(136),pos(5),px(211),odds(m.loot));
                label(L::joinOdds,split+px(177),pos(6),px(308));
                label(L::ascii,end-px(136),pos(6),px(211),odds(m.join));
                if (data.recruited) number(L::storedHere,7,m.owned);
            }
        }
        int bottom=y+8*pitch+px(22);
        ink.frame(x,bottom,w,px(124),g.scale);
        label(L::ascii,x+px(108),bottom+px(32),px(172),std::to_string(rows.empty()?0:focus+1)+" / "+std::to_string(rows.size()));
        label(filter ? (tab==0 ? L::alliesMet : tab==1 ? L::myPlaces : L::boxesLeft) :
                  (tab==0 ? L::sightings : tab==1 ? L::mapList : L::chestList),x+px(348),bottom+px(32),px(268));
        label(L::logHint,x+px(770),bottom+px(32),px(548),{},255,px(25));
        label(tab?L::logNotice:L::baseInfo,g.w/2,bottom+px(85),w-px(54),{},203,px(28));
    }
};
inline Reader reader;
}
