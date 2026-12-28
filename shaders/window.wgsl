// Resolve DQ window geometry in subpixel space. This runs before the GS
// depth, transparency and colour tests, retaining fades and stack order.
fn uiTex(base: u32, xy: vec2<i32>) -> f32 {
    let pt=vec2<u32>(clamp(xy,vec2<i32>(0),vec2<i32>(127)));
    let index=pt.x+128u*pt.y;
    return f32((tables[base+index/4u]>>((index&3u)*8u))&255u)/255.0;
}
fn uiMask(base: u32, st: vec2<f32>) -> f32 {
    // Pixel masks have four coverage levels on a fixed 16x16 grid.
    // Sample with hard edges, integrating only the output pixel footprint.
    if ((base & 0x80000000u) != 0u) {
        let pt=vec2<u32>(clamp(st*16.,vec2<f32>(0.),vec2<f32>(15.)));
        let index=pt.x+16u*pt.y;
        let word=tables[(base&0x7fffffffu)+index/4u];
        return f32((word>>((index&3u)*8u))&255u)/255.;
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
fn uiPaint(kind: u32, base: u32, local: vec2<f32>, extent: vec2<f32>) -> vec2<f32> {
    let unit=local/extent;
    if(kind==16u || kind==17u){
        let ratio=select(vec2<f32>(1.),vec2<f32>(120./126.,124./113.),kind==17u);
        let point=(unit-0.5)*ratio+0.5;

        // Integrate a small sample footprint. No filtering of console ink.
        let d=ratio*vec2<f32>(0.25/f32(SCALE))/extent;
        let o=vec2<f32>(d.x,-d.y);
        let coverage=(uiMask(base,point-d)+uiMask(base,point+d)+uiMask(base,point-o)+uiMask(base,point+o))*.25;
        return vec2<f32>(1.,coverage);
    }
    if(kind==14u){return vec2<f32>(0.,1.);}
    let aa=0.65/f32(SCALE);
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
    let corner=vec2<f32>(6.0)-q;
    let rim=length(max(corner,vec2<f32>(0.)))+min(max(corner.x,corner.y),0.)-3.20;
    let fg=1.0-smoothstep(1.28-aa,1.28+aa,abs(rim));
    let key=1.0-smoothstep(2.27-aa,2.27+aa,abs(rim));
    let paint=mix(0.17,0.79 - 0.125 * smoothstep(0.,1.5,abs(rim)),fg);
    return vec2<f32>(paint,key);
}
