"""Bitmap Latin lettering for the dialogue and small menu sizes."""
from functools import lru_cache
import unicodedata

CHARS = 'BiancMg!AIJemW01?H'

def draw(ch, face):
    big = face == 'han12'
    assert big or face == 'han10'
    cap = 9 if big else 7
    bottom = cap - 1
    shoulder = 3 if big else 2
    mid = bottom // 2
    ink = set()

    def h(y, start, stop):
        ink.update((x, y) for x in range(start, stop+1))

    def v(x, start, stop):
        ink.update((x, y) for y in range(start, stop+1))

    def loop(w, top, end):
        h(top, 1, w-2)
        h(end, 1, w-2)
        v(0, top+1, end-1)
        v(w-1, top+1, end-1)

    w = 5 if big else 4
    r = w-1
    if ch == 'H':
        v(0,0,bottom)
        v(r,0,bottom)
        h(mid,0,r)
    elif ch == 'A':
        if big:
            h(0,2,2)
            v(1,1,2)
            v(3,1,2)
        else:
            h(0,1,2)
        v(0,3 if big else 1,bottom)
        v(r,3 if big else 1,bottom)
        h(mid+big,0,r)
    elif ch == 'B':
        v(0,0,bottom)
        for y in [0,mid,bottom]:
            h(y,0,r-1)
        v(r,1,mid-1)
        v(r,mid+1,bottom-1)
    elif ch == 'I':
        v(int(big),0,bottom)
        if big:
            h(0,0,2)
            h(bottom,0,2)
    elif ch == 'J':
        r = 4 if big else 2
        v(r,0,bottom-1)
        h(bottom,1,r-1)
        h(bottom-1,0,0)
    elif ch == 'M':
        v(0,0,bottom)
        v(4,0,bottom)
        for x in [1,3]:
            v(x, 2 if big else 1, 3 if big else 1)
        v(2,mid if big else mid-1,mid+big)
    elif ch == 'W':
        if big:
            for x in [0,6]:
                v(x,0,6)
            v(3,1,4)
            for x in [2,4]:
                v(x,5,6)
            for x in [1,5]:
                v(x,7,8)
        else:
            for x in [0,4]:
                v(x,0,3)
            v(2,1,3)
            for x in [1,3]:
                v(x,4,6)
    elif ch == 'a':
        loop(r,shoulder,bottom)
        v(r-1,shoulder,bottom-1)
        if big:
            h(bottom,r,r)
        else:
            h(bottom,r-1,r-1)
    elif ch in 'ce':
        if big:
            loop(r,shoulder,bottom)
            ink.difference_update((r-1,y) for y in range(shoulder+2,bottom-1))
        else:
            v(0,shoulder+1,bottom-1)
            h(shoulder,1,2 if ch=='c' else 1)
            h(bottom,1,2)
            if ch=='e':
                h(shoulder+1,2,2)
        if ch=='e':
            h(shoulder+2,0,r-1)
    elif ch == 'g':
        loop(r,shoulder,bottom-1)
        v(r-1, shoulder, bottom+big)
        h(bottom+1+big,1 if big else 0,r-2)
        if big:
            h(bottom+1,0,0)
    elif ch == 'i':
        h(shoulder-2,0,0)
        v(0,shoulder,bottom)
    elif ch in 'mn':
        v(0,shoulder,bottom)
        if ch=='m':
            for x in [1,3]:
                h(shoulder,x,x)
                v(x+1,shoulder+1,bottom)
        else:
            h(shoulder,1,r-2)
            v(r-1,shoulder+1,bottom)
    elif ch == '0':
        loop(w,0,bottom)
        for x in range(1,r):
            h(mid+x-2,x,x)
    elif ch == '1':
        v(1,0,bottom)
        h(1,0,0)
        h(bottom,0,2)
    elif ch == '!':
        v(0,0 if big else -1,bottom-2)
        h(bottom,0,0)
    elif ch == '?':
        top=0 if big else -1
        h(top,1,r-1)
        v(0,top+1,top+1+big)
        v(r,top+1,top+3)
        for x in range(2,r):
            h(top+3+r-x,x,x)
        v(2,top+3+r-2,bottom-2)
        h(bottom,2,2)
    else:
        raise KeyError(ch)
    width = max(x for x,y in ink)+1
    assert all(0<=x<width and 0<=y+3<cap+5 for x,y in ink)
    return dict(advance=width+1,left=1,width=width,points=sorted([x,y+3] for x,y in ink))

# Supplement the measured specimen with original bitmap letterforms. Rows
# are packed left to right, high bit first, one hexadecimal nibble per
# four columns. Small text uses a compact seven-row design.
CAPS = {
    'C':'0e111010101010110e', 'D':'1e111111111111111e',
    'E':'1f1010101e1010101f','F':'1f1010101e10101010',
    'G':'0e111010171111110e','K':'111214181814141211',
    'L':'10101010101010101f','N':'111119191515131311',
    'O':'0e111111111111110e','P':'1e1111111e10101010',
    'Q':'0e111111111115120d','R':'1e1111111e14121211',
    'S':'0e111008040201110e','T':'1f0404040404040404',
    'U':'11111111111111110e','V':'111111110a0a0a0404',
    'X':'11110a0a040a0a1111','Y':'11110a0a0404040404',
    'Z':'1f010202040808101f','2':'0e111101020408101f',
    '3':'0e111101060111110e','4':'020206060a121f0202',
    '5':'1f10101e010101110e','6':'0e1110101e1111110e',
    '7':'1f1101020204040808','8':'0e1111110e1111110e',
    '9':'0e1111110f0101110e',
}
LOWER = {
    'b':'0808080e090909090e','d':'010101070909090907',
    'f':'0304040f0404040404','h':'0808080e0909090909',
    'j':'0001000101010101010106','k':'080808090a0c0c0a09',
    'l':'010101010101010101','o':'000000060909090906',
    'p':'0000000e0909090e080808','q':'0000000709090907010101',
    'r':'000000050604040404','s':'00000007080601010e',
    't':'000202070202020201','u':'000000090909090907',
    'v':'00000011110a0a0404','w':'00000049492a2a1414',
    'x':'000000090906060909','y':'00000011110a0a04040408',
    'z':'0000000f010204080f',
}
SIGNS = {
    '.':(8,'01'), ',':(8,'0201'), ':':(3,'010000000001'),
    ';':(3,'02000000000201'), "'":(0,'010101'), '"':(0,'050505'),
    '’':(0,'010102'), '‘':(0,'010202'), '“':(0,'050a0a'), '”':(0,'05050a'),
    '(': (0,'010202040404020201'), ')':(0,'040202010101020204'),
    '-':(5,'07'),'+':(3,'04041f0404'),'/':(0,'010102020404080810'),
    '%':(0,'191902020408081313'), '=':(4,'0f000f'), '…':(8,'15'),
    '<':(2,'0102040201'),'>':(2,'0402010204'),'&':(0,'0c12120c081512120d'),
    '*':(2,'150e1f0e15'),'_':(8,'1f'), '#':(1,'0a0a1f0a1f0a0a'),
    '[':(0,'070404040404040407'),']':(0,'070101010101010107'),
}

@lru_cache(None)
def points(ch, small):
    if ch in CHARS:
        d=draw(ch, 'han10' if small else 'han12')
        return d['width'],tuple((x,y-3) for x,y in d['points'])
    if ch in '¡¿':
        width, dots=points('!' if ch=='¡' else '?',small)
        return width,tuple((width-1-x,(7 if small else 9)-y) for x,y in dots)
    base,*marks=unicodedata.normalize('NFD',ch)
    if marks and base in 'aeiounuAEIOUNU' and marks[0] in ('\u0300','\u0301','\u0302','\u0303','\u0308'):
        width, dots=points(base,small)
        center=width//2
        if base=='i':
            width,center=2,0
            dots=tuple((x,y) for x,y in dots if y>= (2 if small else 3))
        top=min(y for x,y in dots)-2
        accent={'\u0300':[(max(0,center-1),top-1),(max(1,center),top)],
                '\u0302':[(center-1,top),(center,top-1),(center+1,top)],
                '\u0301':[(center,top),(center+1,top-1)],
                '\u0308':[(center-1,top),(center+1,top)],
                '\u0303':[(0,top),(1,top-1),(2,top),(3,top-1)]}[marks[0]]
        return max(width,max(x for x,y in accent)+1),dots+tuple(accent)
    if ch not in CAPS and ch not in LOWER and ch not in SIGNS:
        return None
    offset, rows=SIGNS[ch] if ch in SIGNS else (0,CAPS.get(ch) or LOWER[ch])
    rows=bytes.fromhex(rows)
    width=max(rows).bit_length()
    pts=[]
    for i,row in enumerate(rows):
        y=i+offset
        if small:
            if ch in CAPS and y in (2,6):continue
            if ch in LOWER and (y in (1,6) or y==10):continue
            y=round(y*.75) if ch in SIGNS else y-(y>1)-(y>6)
        for x in range(width):
            if row & (1<<(width-1-x)):
                pts.append((x,y))
    return width,tuple(pts)

def advance(ch, small):
    if ch==' ':return 3 if small else 4
    item=points(ch, small)
    return item[0]+1 if item else None
