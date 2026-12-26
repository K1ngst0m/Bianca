    let titleBlock=(data[r+10u]>>8u)&0x7fffffu;
    if (titleBlock!=0u && psm==0u && SCALE>1u) {
        let loc=locate(psm,data[r],data[r+1u],x,y);
        for(var j=0u;j<SCALE;j++){
            let ty=(y&15u)*4u+(4u*j+2u)/SCALE;
            let row=tables[titleBlock*1024u+ty*16u+(x&15u)];
            for(var i=0u;i<SCALE;i++){
                let value=(row>>(((4u*i+2u)/SCALE)*8u))&255u;
                atomicStore(&vram[loc.word*SCALE*SCALE+j*SCALE+i],(v&0xff000000u)|value*0x010101u);
            }
        }
        return;
    }
