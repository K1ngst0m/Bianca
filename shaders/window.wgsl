// Resolve DQ window geometry in subpixel space. This runs before the GS
// depth, transparency and colour tests, retaining fades and stack order.
fn uiTex(base: u32, xy: vec2<i32>) -> f32 {
    let pt=vec2<u32>(clamp(xy,vec2<i32>(0),vec2<i32>(127)));
    let index=pt.x+128u*pt.y;
    return f32((tables[base+index/4u]>>((index&3u)*8u))&255u)/255.0;
}
fn uiMask(base: u32, st: vec2<f32>) -> f32 {
    // The alternate mask already contains the original pixel cells.
    if ((base & 0x80000000u) != 0u) {
        let xy=vec2<u32>(clamp(floor(st*128.),vec2<f32>(0.),vec2<f32>(127.)));
        let bit=xy.y*128u+xy.x;
        return f32((tables[(base & 0x1fffffffu)+bit/32u]>>(bit%32u))&1u);
    }
    let v=st*128.0-0.5;
    let a=vec2<i32>(floor(v));
    let t=fract(v);
    let r=mix(uiTex(base,a),uiTex(base,a+vec2<i32>(1,0)),t.x);
    let b=mix(uiTex(base,a+vec2<i32>(0,1)),uiTex(base,a+vec2<i32>(1,1)),t.x);
    return mix(r,b,t.y);
}
// Local DQ page-turn icon. The silver face sits above a short dark edge.
fn uiPageDistance(p: vec2<f32>) -> f32 {
    let head = max(6.0 - p.x, (abs(p.y - 7.25) + 0.92 * (p.x - 13.55)) * 0.736);
    let stem = max(abs(p.y - 7.25) - 2.60, abs(p.x - 5.00) - 3.55);
    return min(head, stem);
}
fn uiPageArrow(p: vec2<f32>, aa: f32) -> vec2<f32> {
    let light = vec2<f32>(0.55, 0.83);
    let edge = uiPageDistance(p);
    let tilt = clamp((uiPageDistance(p + light * 0.16) -
                      uiPageDistance(p - light * 0.16)) / 0.32, -1., 1.);
    let bevel = smoothstep(-0.76, -0.06, edge);
    let face = mix(0.91, 0.79 - 0.21 * tilt, bevel);
    let front = 1.0 - smoothstep(-aa, aa, edge);
    // Composite in sprite space. The game still modulates the entire icon
    // as one unit, including while it flashes above a transparent window.
    let stepBack = vec2<f32>(1.22, 1.62);
    let side = min(edge, uiPageDistance(p - stepBack * 0.44));
    let shade = uiPageDistance(p - stepBack);
    let wall = (1.0 - smoothstep(-aa, aa, side)) * (1.0 - front);
    let drop = (1.0 - smoothstep(-0.38-aa, 0.26+aa, shade)) * 0.83 * (1.0 - front - wall);
    let opacity = front + wall + drop;
    let color = front * face + wall * 0.39 + drop * 0.215;
    return vec2<f32>(color / max(0.0001, opacity), opacity);
}
fn windowRim(d: f32, aa: f32) -> vec2<f32> {
    let falloff=select(RIM_INNER_VALUE, RIM_OUTER_VALUE, d < RIM_CROWN_VALUE);
    let brightness=mix(RIM_SILVER_VALUE, RIM_KEY_VALUE, smoothstep(0.,falloff,abs(d-RIM_CROWN_VALUE)));
    let t=clamp(abs(d-RIM_CROWN_VALUE)/falloff,0.,1.);
    let opacity=1.-RIM_TRANSMISSION_VALUE-RIM_EDGE_LIGHT_VALUE*t;
    let coverage=smoothstep(-aa,aa,d)*(1.-smoothstep(RIM_DEPTH_VALUE-aa,RIM_DEPTH_VALUE+aa,d));
    return vec2<f32>(brightness/opacity,opacity*coverage);
}
fn uiPaint(kind: u32, base: u32, local: vec2<f32>, extent: vec2<f32>) -> vec2<f32> {
    let unit=local/extent;
    if(kind==16u || kind==17u){
        let ratio=select(vec2<f32>(1.),vec2<f32>(120./126.,124./113.),kind==17u);
        let point=(unit-0.5)*ratio+0.5;

        if ((base & 0x80000000u) != 0u) {
            // A single sample must land inside each source column. At 1x
            // the wide layout has only one screen pixel per Latin dot.
            if (SCALE == 1u && (base & 0x40000000u) != 0u) {
                let phase = select(0., 0.5, (base & 0x20000000u) != 0u);
                let col = (point.x - 0.5) * min(14., extent.x) + 7.;
                let u = (floor(col - phase) + phase + 0.5) / 14.;
                return vec2<f32>(1.,uiMask(base,vec2f(u,point.y)));
            }
            return vec2<f32>(1.,uiMask(base,point));
        }
        // Integrate a small sample footprint. No filtering of console ink.
        let d=ratio*vec2<f32>(0.25/f32(SCALE))/extent;
        let o=vec2<f32>(d.x,-d.y);
        let coverage=(uiMask(base,point-d)+uiMask(base,point+d)+uiMask(base,point-o)+uiMask(base,point+o))*.25;
        return vec2<f32>(1.,coverage);
    }
    if(kind==14u){return vec2<f32>(0.,1.);}
    let aa=0.65/f32(SCALE);
    if(kind==18u){
        // A single contour for the raised name and main window. The
        // original top-edge sprite owns the seam, including its alpha.
        let sx=select(1.,0.75,(base&65536u)!=0u);
        let x=select(local.x,extent.x-local.x,(base&131072u)!=0u)/sx;
        let width=f32(base&65535u);
        let r=RIM_NAME_RADIUS_VALUE;
        let top=extent.y-16.;
        let u=x-(RIM_NAME_OFFSET_VALUE-16.);
        let dx=r-min(u,width-u);
        let dy=r-local.y;
        let tab=r-select(max(dx,dy),length(vec2<f32>(dx,dy)),min(dx,dy)>0.);
        let main=local.y-top;
        let overlap=max(0.,RIM_JOINT_VALUE-abs(main-tab));
        let d=max(main,tab)+0.25*overlap*overlap/RIM_JOINT_VALUE;
        let border=windowRim(d,aa);
        if(local.y>top+RIM_DEPTH_VALUE+aa){return vec2<f32>(0.);}
        let fill=.5*smoothstep(RIM_DEPTH_VALUE-aa,RIM_DEPTH_VALUE+aa,d)*(1.-step(top+4.,local.y));
        let alpha=border.y+fill;
        return vec2<f32>(border.x*border.y/max(alpha,.001),alpha);
    }
    if(kind==13u){
        return vec2<f32>(0.73,1.0-smoothstep(0.8-aa,0.8+aa,abs(local.y-8.0)));
    }
    if(kind>=10u) {
        // Menu triangle, page arrow and the small downward continuation.
        let p=unit*16.0;
        var sd=max(3.6-p.x,abs(p.y-8.0)+0.75*(p.x-12.7));
        if(kind==11u){return uiPageArrow(p, aa);}
        if(kind==12u){sd=max(5.0-p.y,0.86*abs(p.x-8.0)+p.y-12.0);}
        return vec2<f32>(1.,1.0-smoothstep(-aa,aa,sd));
    }
    // Nine-slice window. Work in original corner units, with straight
    // edges independent of the length of the lists and animated clips.
    let col=(kind-1u)%3u;
    let row=(kind-1u)/3u;
    var q=unit*16.;
    if(col==2u){q.x=16.-q.x;}
    if(row==2u){q.y=16.-q.y;}
    if(col==1u){q.x=16.;}
    if(row==1u){q.y=16.;}
    let corner=vec2<f32>(RIM_RADIUS_VALUE)-q;
    let outside=length(max(corner,vec2<f32>(0.)))+min(max(corner.x,corner.y),0.);
    return windowRim(RIM_RADIUS_VALUE-outside,aa);
}
