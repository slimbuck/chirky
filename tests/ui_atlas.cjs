// Interface atlas (docs/ui-service.md): the manifest, the reviewed atlas image
// and the compiled header must describe the same texels.
const {test}=require('node:test'),assert=require('node:assert/strict'),fs=require('node:fs'),crypto=require('node:crypto'),zlib=require('node:zlib');

const manifest=JSON.parse(fs.readFileSync('assets/ui/manifest.json','utf8'));
const header=fs.readFileSync('src/ui_atlas.h','utf8');
const {width,height}=manifest.atlas;

// An 8-bit grey PNG with unfiltered rows, as tools/ui-atlas.swift writes it.
function readAtlas(){
  const png=fs.readFileSync('assets/ui/atlas.png');
  assert.equal(png.readUInt32BE(16),width);assert.equal(png.readUInt32BE(20),height);
  assert.equal(png[24],8,'bit depth');assert.equal(png[25],0,'greyscale');
  const chunks=[];
  for(let p=8;p<png.length;){const n=png.readUInt32BE(p);if(png.toString('ascii',p+4,p+8)==='IDAT')chunks.push(png.subarray(p+8,p+8+n));p+=n+12;}
  const raw=zlib.inflateSync(Buffer.concat(chunks));
  assert.equal(raw.length,(width+1)*height);
  const texels=new Uint8Array(width*height);
  for(let y=0;y<height;y++){assert.equal(raw[y*(width+1)],0,'unfiltered row');texels.set(raw.subarray(y*(width+1)+1,(y+1)*(width+1)),y*width);}
  return texels;
}
const atlas=readAtlas();
const at=(x,y)=>atlas[y*width+x];

// Every distinct cell: glyphs (the hand-drawn arrows are shared by the faces) and shapes.
function cells(){
  const seen=new Map();
  for(const face of manifest.faces)for(const [,x,y,w,h] of face.glyphs)if(w)seen.set(`${x},${y},${w},${h}`,{x,y,w,h});
  for(const [x,y,w,h] of Object.values(manifest.shapes))seen.set(`${x},${y},${w},${h}`,{x,y,w,h});
  return [...seen.values()];
}

test('interface atlas files match the hashes in the manifest',()=>{
  assert.equal(manifest.version,1);assert.equal(manifest.command,'sh tools/build-ui-atlas.sh');
  for(const [file,hash] of Object.entries(manifest.hashes))
    assert.equal(crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex'),hash,`${file} changed without rebuilding the atlas`);
  for(const file of ['assets/ui/source/Nunito.woff2','assets/ui/shapes.txt','src/ui_atlas.h','assets/ui/atlas.png'])assert(manifest.hashes[file],file);
  assert.match(fs.readFileSync('assets/ui/source/OFL.txt','utf8'),/SIL Open Font License/);
});

test('interface atlas has native dimensions, sixteen opacities and a clear gutter round every cell',()=>{
  assert.equal(width,256);assert(height>=32&&height<=256&&(height&(height-1))===0,'power-of-two height');
  assert.equal(manifest.atlas.texelsPerPixel,1);assert.equal(manifest.atlas.gutter,1);assert.equal(manifest.atlas.levels,16);
  const levels=new Set();
  for(const v of atlas){assert.equal(v%17,0,'a texel is one of sixteen opacities');levels.add(v/17);}
  assert.equal(levels.size,16);
  const all=cells();assert.equal(all.length,manifest.atlas.cells);
  const owner=new Int32Array(width*height).fill(-1);
  all.forEach((c,i)=>{
    assert(c.x>=1&&c.y>=1&&c.x+c.w<=width-1&&c.y+c.h<=height-1,'cell and gutter inside the atlas');
    for(let y=c.y;y<c.y+c.h;y++)for(let x=c.x;x<c.x+c.w;x++){assert.equal(owner[y*width+x],-1,'cells overlap');owner[y*width+x]=i;}
  });
  all.forEach((c,i)=>{
    for(let y=c.y-1;y<=c.y+c.h;y++)for(let x=c.x-1;x<=c.x+c.w;x++){
      if(x>=c.x&&x<c.x+c.w&&y>=c.y&&y<c.y+c.h)continue;
      assert.equal(at(x,y),0,'gutter texel is clear');assert.equal(owner[y*width+x],-1,`cell ${i} touches another cell`);
    }
    // Trimmed to its ink: no wasted rows or columns, so offsets mean what they say.
    const row=y=>{for(let x=c.x;x<c.x+c.w;x++)if(at(x,y))return true;return false;};
    const column=x=>{for(let y=c.y;y<c.y+c.h;y++)if(at(x,y))return true;return false;};
    assert(row(c.y)&&row(c.y+c.h-1)&&column(c.x)&&column(c.x+c.w-1),'cell is trimmed to its ink');
  });
  atlas.forEach((v,i)=>{if(v)assert.notEqual(owner[i],-1,'ink outside every cell');});
});

test('interface faces list every supported character with usable metrics',()=>{
  assert.deepEqual(manifest.glyph,['code','x','y','w','h','left','top','advance']);
  assert.deepEqual(manifest.faces.map(f=>[f.name,f.family,f.size,f.weight,f.line]),[['text','Nunito',10,700,12],['bold','Nunito',11,800,13]]);
  const extras=[...'×·é–—‘’“”…←↑→↓'].map(c=>c.codePointAt(0)).sort((a,b)=>a-b);
  for(const face of manifest.faces){
    const codes=face.glyphs.map(g=>g[0]);
    assert.deepEqual(codes.slice(0,95),Array.from({length:95},(_,i)=>32+i),'ASCII first, in order');
    assert.deepEqual(codes.slice(95),extras,'extras sorted by code');
    assert(Number.isInteger(face.xHeight)&&face.xHeight>=4,'x-height is a whole number of texels');
    assert(face.capHeight>face.xHeight&&face.ascent+face.descent>=face.line,'metrics');
    for(const [code,,,w,h,left,top,advance] of face.glyphs){
      assert(advance>=2&&advance<=14,`advance of ${code}`);
      if(!w){assert.equal(code,32,'only the space is blank');continue;}
      assert(top<=face.ascent&&top-h>=-face.descent,`glyph ${code} stays inside its line`);
      assert(left>=-2&&left+w<=advance+2,`glyph ${code} stays near its advance`);
    }
    // Capitals and digits stand on the baseline at cap height; lower-case x at x-height.
    const glyph=c=>face.glyphs[c.charCodeAt(0)-32];
    const strongest=(g,row)=>{let v=0;for(let x=g[1];x<g[1]+g[3];x++)v=Math.max(v,at(x,g[2]+row)/17);return v;};
    for(const c of 'HEFLTZ'){
      const g=glyph(c);
      assert.equal(g[6]-g[4],0,`${c} stands on the baseline`);
      assert(strongest(g,g[4]-1)>=8,`${c} has a firm bottom row`);
    }
    assert(glyph('H')[4]>=face.capHeight&&glyph('H')[4]<=face.capHeight+1,'H is the cap height');
    // The outlines are stretched so the x-height is whole: the flat top of z
    // fills one row, and anything above it is the faintest of smudges.
    const z=glyph('z'),top=z[6]-face.xHeight;
    assert(top===0||top===1,'z is the x-height, with at most one row of overshoot');
    assert(strongest(z,top)>=13,'the top of z is one solid row');
    if(top)assert(strongest(z,0)<=2,'overshoot above the x-height is faint');
  }
  // The four arrows are one hand-drawn cell each, shared by both faces.
  for(const code of [0x2190,0x2191,0x2192,0x2193]){
    const [a,b]=manifest.faces.map(f=>f.glyphs.find(g=>g[0]===code));
    assert.deepEqual(a,b);assert.deepEqual(a.slice(3),[7,7,1,7,9]);
    for(let y=a[2];y<a[2]+7;y++)for(let x=a[1];x<a[1]+7;x++)assert(at(x,y)===0||at(x,y)===255,'arrows are hard-edged');
  }
});

test('interface shapes are the nine-slice box, its ring and the round cap',()=>{
  const {box,ring,cap}=manifest.shapes;
  assert.deepEqual(box.slice(2),[9,9]);assert.deepEqual(ring.slice(2),[9,9]);assert.deepEqual(cap.slice(2),[11,11]);
  const on=(s,x,y)=>x>=0&&y>=0&&x<s[2]&&y<s[3]&&at(s[0]+x,s[1]+y)!==0;
  for(const s of [box,ring,cap])for(let y=0;y<s[3];y++)for(let x=0;x<s[2];x++){
    const v=at(s[0]+x,s[1]+y);assert(v===0||v===255,'masks are hard-edged');
    assert.equal(on(s,x,y),on(s,s[2]-1-x,y),'left-right symmetric');assert.equal(on(s,x,y),on(s,x,s[3]-1-y),'top-bottom symmetric');
  }
  // The stretched middle row and column of the box are solid, so a panel of any size has no holes.
  for(let i=0;i<9;i++){assert(on(box,4,i));assert(on(box,i,4));}
  // The ring is exactly the box's outline, and its middle is empty.
  for(let y=0;y<9;y++)for(let x=0;x<9;x++){
    const edge=on(box,x,y)&&!(on(box,x-1,y)&&on(box,x+1,y)&&on(box,x,y-1)&&on(box,x,y+1));
    assert.equal(on(ring,x,y),edge,`ring texel ${x},${y}`);
  }
  // The cap's middle column is solid top to bottom, so a wide cap has flat edges.
  for(let y=0;y<11;y++)assert(on(cap,5,y));
});

test('the compiled header holds the same texels, glyphs and shapes as the manifest',()=>{
  const constant=name=>Number(header.match(new RegExp(`${name}=(\\d+)`))[1]);
  assert.equal(constant('UI_ATLAS_WIDTH'),width);assert.equal(constant('UI_ATLAS_HEIGHT'),height);
  assert.equal(constant('UI_ATLAS_LEVELS'),16);assert.equal(constant('UI_FACE_COUNT'),manifest.faces.length);
  assert.equal(constant('UI_GLYPH_COUNT'),manifest.faces[0].glyphs.length);
  const packed=header.slice(header.indexOf('ui_atlas_levels[')).match(/\{([\d,\s]+)\}/)[1].split(',').filter(s=>s.trim()).map(Number);
  assert.equal(packed.length,width*height/2);
  packed.forEach((byte,i)=>{assert.equal((byte>>4)*17,atlas[i*2]);assert.equal((byte&15)*17,atlas[i*2+1]);});
  const faces=header.slice(header.indexOf('ui_faces['),header.indexOf('ui_shape_')).split('/* ').slice(1);
  assert.equal(faces.length,manifest.faces.length);
  faces.forEach((text,i)=>{
    const face=manifest.faces[i],metrics=text.match(/\{(\d+),(\d+),(\d+),(\d+),(\d+),\{/).slice(1).map(Number);
    assert.deepEqual(metrics,[face.line,face.ascent,face.descent,face.capHeight,face.xHeight]);
    const glyphs=[...text.matchAll(/\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}/g)].map(m=>m.slice(1).map(Number));
    assert.deepEqual(glyphs,face.glyphs);
  });
  for(const [name,rect] of Object.entries(manifest.shapes))
    assert.deepEqual(header.match(new RegExp(`ui_shape_${name}=\\{(\\d+),(\\d+),(\\d+),(\\d+)\\}`)).slice(1).map(Number),rect);
  // The line heights games lay out with are the atlas's.
  const api=fs.readFileSync('include/chirky_ui.h','utf8');
  assert.equal(Number(api.match(/CHIRKY_UI_TEXT_LINE=(\d+)/)[1]),manifest.faces[0].line);
  assert.equal(Number(api.match(/CHIRKY_UI_BOLD_LINE=(\d+)/)[1]),manifest.faces[1].line);
});
