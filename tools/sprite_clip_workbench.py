#!/usr/bin/env python3
"""Generate an offline, self-contained frame annotation workbench for a .spc.

Requires Pillow. The source document and PNG pages are read, never changed.
The output HTML is new and embeds the validated pages so it can open offline.
Edits export an AliyatSpriteClipAnnotations2D v1 sidecar for reimport and
bound version-2 action/facing routes for game integration.
"""

from __future__ import annotations

import argparse
import base64
import json
from pathlib import Path

from PIL import Image

from import_sprite_clips import safe_member

MAX_DOCUMENT_BYTES = 8 * 1024 * 1024
MAX_PAGE_BYTES = 16 * 1024 * 1024
MAX_TOTAL_PAGE_BYTES = 64 * 1024 * 1024
MAX_DECODED_PIXELS = 32 * 1024 * 1024
Image.MAX_IMAGE_PIXELS = MAX_DECODED_PIXELS


def build_payload(manifest: Path, asset_root: Path) -> dict:
    if manifest.stat().st_size > MAX_DOCUMENT_BYTES:
        raise ValueError("Sprite clip document exceeds 8 MiB")
    document = json.loads(manifest.read_text(encoding="utf-8"))
    if not isinstance(document, dict) or document.get("format") != "AliyatSpriteClips2D" \
            or type(document.get("version")) is not int or document["version"] != 1:
        raise ValueError("Unsupported sprite clip document")
    pages = document.get("pages")
    clips = document.get("clips")
    if not isinstance(pages, list) or not 1 <= len(pages) <= 64 \
            or not isinstance(clips, list) or not 1 <= len(clips) <= 256:
        raise ValueError("Invalid page or clip count")
    if any(not isinstance(clip, dict) or not isinstance(clip.get("name"), str)
           or not isinstance(clip.get("frames"), list)
           or not 1 <= len(clip["frames"]) <= 4096 for clip in clips):
        raise ValueError("Invalid clip entries")
    if sum(len(clip["frames"]) for clip in clips) > 16384:
        raise ValueError("Frame budget exceeded")
    names = [clip["name"] for clip in clips]
    if len(set(names)) != len(names):
        raise ValueError("Duplicate clip name")

    root = asset_root.resolve(strict=True)
    if not root.is_dir():
        raise ValueError("Asset root is not a directory")
    images = []
    total_bytes = total_pixels = 0
    seen_pages = set()
    for page in pages:
        if not isinstance(page, dict) or not isinstance(page.get("texture"), str) \
                or not safe_member(page["texture"]):
            raise ValueError("Invalid atlas page path")
        logical = page["texture"]
        if logical in seen_pages:
            raise ValueError(f"Duplicate atlas page: {logical}")
        seen_pages.add(logical)
        source = root / logical
        part = source
        while part != root:
            if part.is_symlink():
                raise ValueError(f"Linked atlas page is not allowed: {logical}")
            part = part.parent
        resolved = source.resolve(strict=True)
        if not resolved.is_relative_to(root) or not resolved.is_file():
            raise ValueError(f"Atlas page escapes asset root: {logical}")
        size = resolved.stat().st_size
        total_bytes += size
        if size > MAX_PAGE_BYTES or total_bytes > MAX_TOTAL_PAGE_BYTES:
            raise ValueError("Atlas compressed byte budget exceeded")
        with Image.open(resolved) as opened:
            if opened.format != "PNG" or opened.size != (
                    page.get("width"), page.get("height")):
                raise ValueError(f"Invalid atlas PNG or dimensions: {logical}")
            total_pixels += opened.width * opened.height
            if total_pixels > MAX_DECODED_PIXELS:
                raise ValueError("Atlas decoded pixel budget exceeded")
            opened.load()
        images.append("data:image/png;base64," +
                      base64.b64encode(resolved.read_bytes()).decode("ascii"))
    for clip in clips:
        for frame in clip["frames"]:
            if not isinstance(frame, dict) or type(frame.get("page")) is not int \
                    or not 0 <= frame["page"] < len(pages):
                raise ValueError(f"Invalid frame page in {clip['name']}")
            for key, length in (("rect", 4), ("canvas", 2), ("trim", 2),
                                ("pivot", 2)):
                if not isinstance(frame.get(key), list) or len(frame[key]) != length \
                        or any(type(value) is not int for value in frame[key]):
                    raise ValueError(f"Invalid frame {key} in {clip['name']}")
            x, y, width, height = frame["rect"]
            canvas_w, canvas_h = frame["canvas"]
            trim_x, trim_y = frame["trim"]
            page = pages[frame["page"]]
            if min(x, y, trim_x, trim_y) < 0 or width < 1 or height < 1 \
                    or x + width > page["width"] or y + height > page["height"] \
                    or trim_x + width > canvas_w or trim_y + height > canvas_h \
                    or type(frame.get("durationMs")) is not int \
                    or not 1 <= frame["durationMs"] <= 60000:
                raise ValueError(f"Invalid frame geometry or timing in {clip['name']}")
    manifest_path = manifest.resolve(strict=True)
    clip_document = (manifest_path.relative_to(root).as_posix()
                     if manifest_path.is_relative_to(root) else "")
    return {"document": document, "images": images,
            "clipDocument": clip_document}


HTML = r"""<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Aliyat Sprite Clip Workbench</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#1b1d23;color:#f1f2f6;font:14px system-ui,sans-serif}
header{padding:14px 22px;border-bottom:1px solid #41444f;display:flex;align-items:center;gap:18px}
h1{font-size:18px;margin:0}.muted{color:#adb4c4}.wrap{display:grid;grid-template-columns:minmax(500px,1fr) 300px;min-height:calc(100vh - 64px)}
main{padding:18px;min-width:0}.toolbar{display:flex;flex-wrap:wrap;align-items:center;gap:9px;margin-bottom:12px}
button,select,input,textarea{background:#30343f;color:#f1f2f6;border:1px solid #5b6271;border-radius:5px;padding:7px}
button{cursor:pointer}button:hover{background:#414a5d}select{min-width:230px}
#clickMode{min-width:150px}#socketName{width:130px}
.stage{display:grid;place-items:center;overflow:auto;min-height:540px;border:1px solid #545b68;border-radius:6px;background-color:#353941;background-image:linear-gradient(45deg,#40454e 25%,transparent 25%),linear-gradient(-45deg,#40454e 25%,transparent 25%),linear-gradient(45deg,transparent 75%,#40454e 75%),linear-gradient(-45deg,transparent 75%,#40454e 75%);background-size:32px 32px;background-position:0 0,0 16px,16px -16px,-16px 0}
canvas{width:800px;height:520px;max-width:none;image-rendering:pixelated;cursor:crosshair}
.timeline{margin-top:12px;display:flex;gap:4px;flex-wrap:wrap}.timeline button{min-width:28px;padding:5px}
.timeline button.active{border-color:#f0c56a;background:#66512d}
aside{border-left:1px solid #41444f;padding:20px;display:flex;flex-direction:column;gap:15px}
label{display:flex;flex-direction:column;gap:6px}label.inline{flex-direction:row;align-items:center}
textarea{min-height:88px;resize:vertical}.hint{font-size:12px;color:#b8bfce;line-height:1.45}
#status{min-height:36px;line-height:1.4}#status.error{color:#ff9c94}
.route-section{border-top:1px solid #41444f;padding-top:14px;display:flex;flex-direction:column;gap:9px}
.route-section select{min-width:0;width:100%}.route-actions{display:flex;gap:7px}.route-actions button{flex:1}
@media(max-width:900px){.wrap{grid-template-columns:1fr}aside{border-left:0;border-top:1px solid #41444f}}
</style></head><body>
<header><h1>Sprite Clip Workbench</h1><span class="muted">离线逐帧预览与标注 · 原始素材不会修改</span></header>
<div class="wrap"><main>
<div class="toolbar"><select id="clip"></select><button id="prev">◀ 帧</button><button id="play">播放</button><button id="next">帧 ▶</button>
<label class="inline">倍率 <input id="zoom" type="range" min="0.001" max="8" step="any" value="3"></label>
<button id="fitFrame">适应当前帧</button>
<label class="inline"><input id="onion" type="checkbox"> 相邻帧</label>
<select id="clickMode"><option value="pivot">点击设置枢轴</option><option value="socket">点击设置挂点</option></select>
<input id="socketName" placeholder="挂点名称" aria-label="挂点名称"></div>
<div class="stage"><canvas id="view" width="800" height="520"></canvas></div>
<div class="timeline" id="timeline"></div>
</main><aside>
<div><strong id="frameTitle"></strong><div class="hint" id="frameInfo"></div></div>
<label class="inline"><input id="loop" type="checkbox"> 循环播放</label>
<label>帧时长（毫秒）<input id="duration" type="number" min="1" max="60000"></label>
<label>枢轴 X <input id="pivotX" type="number" min="-8192" max="16384"></label>
<label>枢轴 Y <input id="pivotY" type="number" min="-8192" max="16384"></label>
<p class="hint">点击模式可设置当前帧枢轴或命名挂点。黄色十字是固定的世界锚点，青色标记是挂点。</p>
<label>入帧提示（逗号分隔）<input id="cues" placeholder="step, attack"></label>
<label>挂点 JSON（画布像素坐标）<textarea id="sockets" spellcheck="false" placeholder='{"hand":[80,60]}'></textarea></label>
<button id="saveFrame">应用当前帧</button>
<button id="applyClipPivot">枢轴应用到本片段全部帧</button>
<button id="applyClipDuration">时长应用到本片段全部帧</button>
<button id="export">导出标注 JSON</button>
<label>载入已有标注 JSON<input id="import" type="file" accept=".json,application/json"></label>
<div class="route-section">
<strong>动作 / 朝向路线</strong>
<p class="hint">路线只选择片段与水平镜像；角色状态和中断规则仍由游戏控制。</p>
<label>片段文档路径（Assets 相对）<input id="routeDocument" placeholder="characters/hero.spc"></label>
<label>已有路线<select id="routeList" size="5" aria-label="已有路线"></select></label>
<div id="routeCoverage" class="hint"></div>
<label>未绑定片段（可选择预览）<select id="unboundClips" size="4" aria-label="未绑定片段"></select></label>
<label>动作名称<input id="routeAction" maxlength="96" placeholder="idle, move, recover"></label>
<label>朝向<select id="routeFacing"></select></label>
<label>播放片段<select id="routeClip"></select></label>
<label class="inline"><input id="routeMirror" type="checkbox"> 水平镜像</label>
<div class="route-actions"><button id="routeNew">新建</button><button id="routeSave">添加 / 更新</button><button id="routeDelete">删除选中</button></div>
<button id="routeExport">导出 .sproutes</button>
<label>载入已有 .sproutes<input id="routeImport" type="file" accept=".sproutes,application/json"></label>
</div>
<div id="status" class="hint"></div>
</aside></div>
<script id="payload" type="text/plain">__PAYLOAD__</script>
<script>
"use strict";
const encoded=document.getElementById("payload").textContent.trim();
const source=JSON.parse(new TextDecoder().decode(Uint8Array.from(atob(encoded),c=>c.charCodeAt(0))));
const original=source.document;
const working=structuredClone(original);
const $=id=>document.getElementById(id);
const canvas=$("view"), ctx=canvas.getContext("2d"), atlas=[];
let clipIndex=0, frameIndex=0, playing=false, elapsed=0, lastTime=0;
let routes=[],selectedRoute=-1,previewMirror=false;
const facings=["any","north","northEast","east","southEast","south","southWest","west","northWest"];
function message(text,bad=false){$("status").textContent=text;$("status").className=bad?"error":"hint"}
function clip(){return working.clips[clipIndex]}function frame(){return clip().frames[frameIndex]}
function zoom(){return Number($("zoom").value)}
function fitFrame(){
  if(!applyFrame())return;
  const f=frame(),[width,height]=f.canvas,[px,py]=f.pivot;
  const dx=Math.max(Math.abs(px),Math.abs(width-px),1);
  const dy=Math.max(Math.abs(py),Math.abs(height-py),1);
  const slider=$("zoom");
  const margin=16;
  slider.value=String(Math.min(Number(slider.max),
    (canvas.width/2-margin)/dx,(canvas.height/2-margin)/dy));
  draw();
}
function imageReady(){
  source.images.forEach((uri,index)=>{const image=new Image();image.onload=draw;image.onerror=()=>message("图集页加载失败："+index,true);image.src=uri;atlas.push(image)});
}
function drawFrame(f,alpha){
  const image=atlas[f.page];if(!image||!image.complete||!image.naturalWidth)return;
  const z=zoom(),r=f.rect,t=f.trim,p=f.pivot;
  ctx.save();ctx.globalAlpha=alpha;ctx.imageSmoothingEnabled=false;
  if(previewMirror){ctx.translate(canvas.width,0);ctx.scale(-1,1)}
  ctx.drawImage(image,r[0],r[1],r[2],r[3],
    Math.round(canvas.width/2+(t[0]-p[0])*z),
    Math.round(canvas.height/2+(t[1]-p[1])*z),r[2]*z,r[3]*z);
  ctx.restore();
}
function draw(){
  ctx.clearRect(0,0,canvas.width,canvas.height);
  if($("onion").checked&&clip().frames.length>1)
    drawFrame(clip().frames[(frameIndex+clip().frames.length-1)%clip().frames.length],0.26);
  drawFrame(frame(),1);
  const cx=canvas.width/2,cy=canvas.height/2;
  ctx.strokeStyle="#f6c862";ctx.lineWidth=1;
  ctx.beginPath();ctx.moveTo(cx-18,cy+.5);ctx.lineTo(cx+18,cy+.5);
  ctx.moveTo(cx+.5,cy-18);ctx.lineTo(cx+.5,cy+18);ctx.stroke();
  const f=frame(),z=zoom();ctx.strokeStyle="#6ce4e0";ctx.fillStyle="#6ce4e0";
  ctx.font="12px system-ui";
  for(const [name,point] of Object.entries(f.sockets||{})){
    const sx=Math.round(cx+(previewMirror?-1:1)*(point[0]-f.pivot[0])*z)+.5;
    const sy=Math.round(cy+(point[1]-f.pivot[1])*z)+.5;
    ctx.beginPath();ctx.moveTo(sx-5,sy);ctx.lineTo(sx+5,sy);
    ctx.moveTo(sx,sy-5);ctx.lineTo(sx,sy+5);ctx.stroke();
    ctx.fillText(name,sx+7,sy-7);
  }
}
function timeline(){
  const root=$("timeline");root.replaceChildren();
  clip().frames.forEach((_,index)=>{const button=document.createElement("button");
    button.textContent=String(index+1);if(index===frameIndex)button.className="active";
    button.onclick=()=>selectFrame(index);root.append(button)});
}
function refreshFrameInfo(){
  const f=frame();
  $("frameInfo").textContent="画布 "+f.canvas.join("×")+" · 裁切 "+f.rect[2]+"×"+f.rect[3]+
    " · 透明底边 "+(f.canvas[1]-f.trim[1]-f.rect[3])+" px"+
    (previewMirror?" · 路线水平镜像预览":"");
}
function sync(){
  const f=frame();$("frameTitle").textContent=clip().name+" · "+(frameIndex+1)+"/"+clip().frames.length;
  refreshFrameInfo();
  $("duration").value=f.durationMs;$("pivotX").value=f.pivot[0];$("pivotY").value=f.pivot[1];
  $("cues").value=(f.cues||[]).join(", ");$("sockets").value=JSON.stringify(f.sockets||{});
  $("loop").checked=clip().loop;
  const active=$("timeline").querySelector(".active");if(active)active.classList.remove("active");
  $("timeline").children[frameIndex]?.classList.add("active");draw();
}
function selectFrame(index){if(!applyFrame())return;frameIndex=index;elapsed=0;sync()}
function selectClip(index,mirror=false){
  if(!applyFrame()){$("clip").value=String(clipIndex);return false}
  clipIndex=index;frameIndex=0;elapsed=0;previewMirror=mirror;
  $("clip").value=String(index);timeline();sync();return true;
}
function pair(value){return Array.isArray(value)&&value.length===2&&value.every(v=>Number.isInteger(v)&&v>=-8192&&v<=16384)}
function applyFrame(report=true){
  const f=frame(),duration=Number($("duration").value),px=Number($("pivotX").value),
    py=Number($("pivotY").value);
  let sockets;
  try{sockets=JSON.parse($("sockets").value||"{}")}catch{if(report)message("挂点 JSON 无效",true);return false}
  const cues=$("cues").value.split(",").map(s=>s.trim()).filter(Boolean);
  if(!Number.isInteger(duration)||duration<1||duration>60000||!pair([px,py])||
      cues.length>16||cues.some(c=>c.length>96)||
      !sockets||Array.isArray(sockets)||typeof sockets!=="object"||
      Object.keys(sockets).length>16||Object.entries(sockets).some(([name,xy])=>
        !name.length||name.length>96||name.includes("\0")||!pair(xy))){
    if(report)message("时长、枢轴、提示或挂点超过格式范围",true);return false;
  }
  const total=clip().frames.reduce((sum,value)=>sum+value.durationMs,0)-f.durationMs+duration;
  if(total>3600000){if(report)message("片段时长不能超过一小时",true);return false}
  f.durationMs=duration;f.pivot=[px,py];f.cues=cues;f.sockets=sockets;
  clip().loop=$("loop").checked;if(report)message("当前帧已应用");draw();return true;
}
function annotation(){
  const changes={};
  working.clips.forEach((c,i)=>{const base=original.clips[i],entry={};
    if(c.loop!==base.loop)entry.loop=c.loop;
    const frames={};
    c.frames.forEach((f,j)=>{const old=base.frames[j],fields={};
      for(const key of ["durationMs","pivot","cues","sockets"]){
        const before=key==="cues"?(old.cues||[]):key==="sockets"?(old.sockets||{}):old[key];
        const after=key==="cues"?(f.cues||[]):key==="sockets"?(f.sockets||{}):f[key];
        if(JSON.stringify(before)!==JSON.stringify(after))fields[key]=after;
      }
      if(Object.keys(fields).length)frames[String(j)]=fields;
    });
    if(Object.keys(frames).length)entry.frames=frames;
    if(Object.keys(entry).length)changes[c.name]=entry;
  });
  return {format:"AliyatSpriteClipAnnotations2D",version:1,clips:changes};
}
function download(){
  if(!applyFrame())return;
  const content=JSON.stringify(annotation(),null,2)+"\n";
  const url=URL.createObjectURL(new Blob([content],{type:"application/json"}));
  const link=document.createElement("a");link.href=url;link.download="sprite-clips.annotations.json";
  link.click();setTimeout(()=>URL.revokeObjectURL(url),1000);message("已导出标注文件，可作为导入器 --annotations 输入");
}
async function importAnnotations(file){
  if(!applyFrame())return;
  const value=JSON.parse(await file.text());
  if(value?.format!=="AliyatSpriteClipAnnotations2D"||value.version!==1||
      !value.clips||typeof value.clips!=="object"||Array.isArray(value.clips)||
      Object.keys(value).sort().join(",")!=="clips,format,version")
    throw Error("标注文件格式不匹配");
  const copy=structuredClone(working);
  for(const [name,change] of Object.entries(value.clips)){
    const target=copy.clips.find(c=>c.name===name);
    if(!target||!change||typeof change!=="object"||Array.isArray(change)||
        Object.keys(change).some(key=>!["loop","frames"].includes(key))||
        ("frames" in change&&(!change.frames||typeof change.frames!=="object"||Array.isArray(change.frames))))
      throw Error("未知或无效片段："+name);
    if("loop" in change){if(typeof change.loop!=="boolean")throw Error("循环值无效");target.loop=change.loop}
    for(const [index,fields] of Object.entries(change.frames||{})){
      if(!/^(0|[1-9][0-9]*)$/.test(index)||!target.frames[Number(index)])
        throw Error("帧编号无效："+index);
      if(!fields||typeof fields!=="object"||Array.isArray(fields)||
          Object.keys(fields).some(key=>!["durationMs","pivot","cues","sockets"].includes(key)))
        throw Error("帧字段无效："+index);
      const f=target.frames[Number(index)];
      if("durationMs" in fields)f.durationMs=fields.durationMs;
      if("pivot" in fields)f.pivot=fields.pivot;
      if("cues" in fields)f.cues=fields.cues;
      if("sockets" in fields)f.sockets=fields.sockets;
    }
  }
  for(const c of copy.clips){let total=0;
    for(const f of c.frames){
      const cues=f.cues||[],sockets=f.sockets||{};
      if(!Number.isInteger(f.durationMs)||f.durationMs<1||f.durationMs>60000||
          !pair(f.pivot)||!Array.isArray(cues)||cues.length>16||
          cues.some(v=>typeof v!=="string"||!v.length||v.length>96)||
          !sockets||typeof sockets!=="object"||Array.isArray(sockets)||
          Object.keys(sockets).length>16||
          Object.entries(sockets).some(([name,xy])=>!name.length||name.length>96||!pair(xy)))
        throw Error("标注值超出格式范围："+c.name);
      total+=f.durationMs;
    }
    if(total>3600000)throw Error("片段时长超过一小时："+c.name);
  }
  working.clips=copy.clips;sync();message("已载入标注，请检查后导出");
}
function byteLength(text){return new TextEncoder().encode(text).length}
function safeRouteDocument(path){
  return typeof path==="string"&&byteLength(path)<=1024&&path.endsWith(".spc")&&
    !path.startsWith("/")&&path.split("/").every(part=>part&&part!=="."&&part!==".."&&
      !/[\x00-\x1f\x7f\\:]/.test(part));
}
function routeValid(value){
  return value&&typeof value==="object"&&!Array.isArray(value)&&
    Object.keys(value).sort().join(",")==="action,clip,facing,mirrorX"&&
    typeof value.action==="string"&&byteLength(value.action)>=1&&byteLength(value.action)<=96&&
    facings.includes(value.facing)&&working.clips.some(c=>c.name===value.clip)&&
    typeof value.mirrorX==="boolean";
}
function validateRoutes(values){
  if(!Array.isArray(values)||!values.length||values.length>512)throw Error("路线数量必须为 1–512 条");
  const seen=new Set();
  for(const value of values){
    if(!routeValid(value))throw Error("路线字段、动作名或片段无效");
    const key=JSON.stringify([value.action,value.facing]);
    if(seen.has(key))throw Error("动作与朝向重复："+value.action+" / "+value.facing);
    seen.add(key);
  }
}
function renderRoutes(){
  const list=$("routeList");list.replaceChildren();
  routes.forEach((route,index)=>{const option=document.createElement("option");
    option.value=String(index);
    option.textContent=route.action+" / "+route.facing+" → "+route.clip+
      (route.mirrorX?" ↔":"");list.append(option)});
  list.selectedIndex=selectedRoute;
  const bound=new Set(routes.map(route=>route.clip));
  const unbound=working.clips.filter(c=>!bound.has(c.name));
  $("routeCoverage").textContent="已绑定 "+bound.size+" / "+working.clips.length+
    " 个片段；未绑定不代表错误，可能留作以后使用。";
  const unused=$("unboundClips");unused.replaceChildren();
  unbound.forEach(c=>{const option=document.createElement("option");
    option.value=c.name;option.textContent=c.name;unused.append(option)});
  unused.selectedIndex=-1;
}
function selectRoute(index){
  selectedRoute=index;
  const route=routes[index];
  if(route){$("routeAction").value=route.action;$("routeFacing").value=route.facing;
    $("routeClip").value=route.clip;$("routeMirror").checked=route.mirrorX;
    selectClip(working.clips.findIndex(c=>c.name===route.clip),route.mirrorX)}
  renderRoutes();
}
function saveRoute(){
  const value={action:$("routeAction").value.trim(),facing:$("routeFacing").value,
    clip:$("routeClip").value,mirrorX:$("routeMirror").checked};
  if(!routeValid(value)){message("路线字段、动作名或片段无效",true);return}
  const next=structuredClone(routes);
  if(selectedRoute>=0)next[selectedRoute]=value;else next.push(value);
  try{validateRoutes(next)}catch(error){message(String(error),true);return}
  routes=next;selectedRoute=selectedRoute<0?routes.length-1:selectedRoute;
  renderRoutes();previewMirror=value.mirrorX;refreshFrameInfo();draw();
  message("路线已更新；导出后供游戏读取");
}
function exportRoutes(){
  const path=$("routeDocument").value.trim();
  if(!safeRouteDocument(path)){message("请填写有效的 Assets 相对 .spc 路径",true);return}
  try{validateRoutes(routes)}catch(error){message(String(error),true);return}
  const ordered=[...routes].sort((a,b)=>a.action<b.action?-1:a.action>b.action?1:
    facings.indexOf(a.facing)-facings.indexOf(b.facing));
  const value={format:"AliyatSpriteClipRoutes2D",version:2,
    clipDocument:path,routes:ordered};
  const content=JSON.stringify(value,null,2)+"\n";
  if(byteLength(content)>256*1024){message("路线文档超过 256 KiB",true);return}
  const url=URL.createObjectURL(new Blob([content],{type:"application/json"}));
  const link=document.createElement("a");link.href=url;
  link.download=path.split("/").pop().replace(/\.spc$/,".sproutes");
  link.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
  message("已导出绑定片段文档的 .sproutes；可用 AY2D_SpriteClipInspect 校验");
}
async function importRoutes(file){
  if(file.size>256*1024)throw Error("路线文档超过 256 KiB");
  const value=JSON.parse(await file.text());
  if(!value||typeof value!=="object"||Array.isArray(value)||
      Object.keys(value).sort().join(",")!=="clipDocument,format,routes,version"||
      value.format!=="AliyatSpriteClipRoutes2D"||value.version!==2||
      !safeRouteDocument(value.clipDocument))throw Error("需要版本 2 的绑定路线文档");
  validateRoutes(value.routes);
  const content=JSON.stringify(value);
  if(byteLength(content)>256*1024)throw Error("路线文档超过 256 KiB");
  routes=structuredClone(value.routes);selectedRoute=-1;
  $("routeDocument").value=value.clipDocument;previewMirror=false;
  renderRoutes();refreshFrameInfo();draw();
  message("已载入 "+routes.length+" 条路线；请检查后导出");
}
function tick(time){
  if(playing&&lastTime){
    elapsed+=Math.max(0,Math.min(250,time-lastTime));
    let budget=64;
    while(elapsed>=frame().durationMs&&budget-->0){
      elapsed-=frame().durationMs;
      if(frameIndex+1<clip().frames.length)frameIndex++;
      else if(clip().loop)frameIndex=0;
      else{playing=false;$("play").textContent="播放";elapsed=0;break}
      sync();
    }
  }
  lastTime=time;requestAnimationFrame(tick);
}
working.clips.forEach((c,i)=>{const option=document.createElement("option");
  option.value=String(i);option.textContent=c.name;$("clip").append(option)});
working.clips.forEach(c=>{const option=document.createElement("option");
  option.value=c.name;option.textContent=c.name;$("routeClip").append(option)});
facings.forEach(name=>{const option=document.createElement("option");
  option.value=name;option.textContent=name;$("routeFacing").append(option)});
$("routeDocument").value=source.clipDocument||"";
$("routeList").onchange=event=>selectRoute(Number(event.target.value));
$("routeNew").onclick=()=>{selectedRoute=-1;$("routeAction").value="";
  $("routeFacing").value="any";$("routeClip").selectedIndex=0;
  $("routeMirror").checked=false;previewMirror=false;
  renderRoutes();refreshFrameInfo();draw();$("routeAction").focus()};
$("routeSave").onclick=saveRoute;
$("routeDelete").onclick=()=>{if(selectedRoute<0)return;
  routes.splice(selectedRoute,1);selectedRoute=-1;previewMirror=false;
  renderRoutes();refreshFrameInfo();draw();message("已删除选中路线")};
$("routeClip").onchange=event=>selectClip(
  working.clips.findIndex(c=>c.name===event.target.value),$("routeMirror").checked);
$("routeMirror").onchange=event=>{previewMirror=event.target.checked;refreshFrameInfo();draw()};
$("unboundClips").onchange=event=>selectClip(
  working.clips.findIndex(c=>c.name===event.target.value));
$("routeExport").onclick=exportRoutes;
$("routeImport").onchange=async event=>{try{if(event.target.files[0])await importRoutes(event.target.files[0])}
  catch(error){message(String(error),true)}event.target.value=""};
$("clip").onchange=event=>selectClip(Number(event.target.value));
$("prev").onclick=()=>selectFrame((frameIndex+clip().frames.length-1)%clip().frames.length);
$("next").onclick=()=>selectFrame((frameIndex+1)%clip().frames.length);
$("play").onclick=()=>{if(!playing&&!applyFrame())return;playing=!playing;$("play").textContent=playing?"暂停":"播放";elapsed=0};
for(const input of document.querySelectorAll("aside input, aside textarea"))
  input.addEventListener("focus",()=>{playing=false;$("play").textContent="播放"});
$("zoom").oninput=draw;$("fitFrame").onclick=fitFrame;$("onion").onchange=draw;
$("saveFrame").onclick=()=>applyFrame();$("export").onclick=download;
$("applyClipPivot").onclick=()=>{if(!applyFrame())return;
  const pivot=[...frame().pivot];for(const f of clip().frames)f.pivot=[...pivot];
  sync();message("已将枢轴应用到本片段全部 "+clip().frames.length+" 帧")};
$("applyClipDuration").onclick=()=>{if(!applyFrame())return;
  const duration=frame().durationMs;
  if(duration*clip().frames.length>3600000){message("整段时长不能超过一小时",true);return}
  for(const f of clip().frames)f.durationMs=duration;
  sync();message("已将时长应用到本片段全部 "+clip().frames.length+" 帧")};
$("import").onchange=async event=>{try{if(event.target.files[0])await importAnnotations(event.target.files[0])}
  catch(error){message(String(error),true)}event.target.value=""};
canvas.onclick=event=>{const box=canvas.getBoundingClientRect(),f=frame(),z=zoom();
  if(!applyFrame())return;
  const x=(event.clientX-box.left)*canvas.width/box.width;
  const y=(event.clientY-box.top)*canvas.height/box.height;
  const point=[Math.round(f.pivot[0]+(previewMirror?-1:1)*(x-canvas.width/2)/z),
    Math.round(f.pivot[1]+(y-canvas.height/2)/z)];
  if($("clickMode").value==="socket"){
    const name=$("socketName").value.trim();
    if(!name||name.length>96||name.includes("\0")){message("请填写有效挂点名称",true);return}
    const sockets={...(f.sockets||{})};sockets[name]=point;
    $("sockets").value=JSON.stringify(sockets);
  }else{
    $("pivotX").value=point[0];$("pivotY").value=point[1];
  }
  applyFrame();
};
imageReady();timeline();sync();requestAnimationFrame(tick);
</script></body></html>
"""


def write_workbench(manifest: Path, asset_root: Path, output: Path) -> dict:
    if output.exists():
        raise ValueError(f"Output already exists: {output}")
    payload = build_payload(manifest, asset_root)
    encoded = base64.b64encode(json.dumps(
        payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8"))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(HTML.replace("__PAYLOAD__", encoded.decode("ascii")),
                      encoding="utf-8")
    return payload


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--asset-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True,
                        help="new self-contained .html file")
    args = parser.parse_args()
    result = write_workbench(args.manifest, args.asset_root, args.output)
    print(f"Wrote {len(result['document']['clips'])} clips and "
          f"{len(result['images'])} atlas pages to {args.output}")


if __name__ == "__main__":
    main()
