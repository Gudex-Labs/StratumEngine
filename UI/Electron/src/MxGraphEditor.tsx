import React, {useEffect, useMemo, useRef, useState} from 'react';
import {createPortal} from 'react-dom';
import type {CSSProperties, PointerEvent as ReactPointerEvent} from 'react';
import {canEditPort, canInsert, changeImageOutput, connect, copyNodes, deleteNodes, editInput, imageOutputs, insertNode,
  linkIssue, moveNodes, parameterTypes, pasteNodes, readCommentBoxes, readGraph, removeCommentBox, renameParameter,
  useImageAsBaseColor, writeCommentBox} from './mx-graph';
import type {CommentBox, Definition, Endpoint, GraphNode, Input, Point} from './mx-graph';
import './mx-graph.css';

export type GraphTexture = {id: string; name: string; path: string; texture?: {format: number}};
type Props = {xml: string; definitions: Definition[]; textures: GraphTexture[]; disabled: boolean;
  onChange: (xml: string) => void; onError: (error: string) => void;
  inspectorHost: HTMLElement | null; onShowSurface:()=>void;
  thumbnail: (id: string) => Promise<string | null>};
type View = Point & {zoom: number};
type Gesture = {kind: 'pan' | 'move' | 'select'; from: Point; view: View;
  positions: Map<string, Point>; additive: boolean; moved: boolean};
type Search = {kind: 'add' | 'find'; at: Point; query: string; image?: Definition};
const width = 208, header = 40, row = 24;
const initialView = {x: 65, y: 66, zoom: 0.85};
const featured = new Set(['base', 'base_color', 'metalness', 'specular', 'specular_roughness',
  'normal', 'coat', 'emission', 'emission_color']);
const subtract = (a: Point, b: Point) => ({x: a.x - b.x, y: a.y - b.y});
const graphPoint = (point: Point, view: View) => ({x: (point.x - view.x) / view.zoom, y: (point.y - view.y) / view.zoom});
const clamp = (value: number, min: number, max: number) => Math.max(min, Math.min(max, value));
const label = (name: string) => name.replace(/_/g, ' ').replace(/\b\w/g, letter => letter.toUpperCase());
const nodeNames: Record<string, string> = {dot: 'Reroute', surfacematerial: 'Material Output', extract: 'Extract Channel',
  separate4: 'Separate RGBA', image: 'Image Texture', normalmap: 'Normal Map', texcoord: 'Texture Coordinates'};
const title = (category: string) => nodeNames[category] ?? label(category);
const socketLabels: Record<string, string> = {base: 'Base Weight', base_color: 'Base Color', specular_roughness: 'Roughness',
  surfaceshader: 'Surface', texcoord: 'UV', outr: 'Red', outg: 'Green', outb: 'Blue', outa: 'Alpha'};
const portLabel = (port: string) => socketLabels[port] ?? label(port);
const outputLabel = (type: string) => imageOutputs.find(mode => mode.type === type)?.label ?? label(type);
function nodeInputs(node: GraphNode) {
  if (node.category === 'image') return node.inputs.filter(port => port.name === 'texcoord' || port.source);
  if (node.category === 'surfacematerial') return node.inputs.filter(port => port.name === 'surfaceshader' || port.source);
  return node.inputs.filter(port => node.category !== 'standard_surface' || featured.has(port.name) || port.source);
}
function nodeHeight(node: GraphNode) {
  return header + (nodeInputs(node).length + node.outputs.length) * row + (node.category === 'image' ? 76 : 8);
}
function bounds(nodes: GraphNode[]) {
  if (!nodes.length) return {x: 0, y: 0, width, height: 180};
  const x = Math.min(...nodes.map(node => node.at.x)), y = Math.min(...nodes.map(node => node.at.y));
  return {x, y, width: Math.max(...nodes.map(node => node.at.x + width)) - x,
    height: Math.max(...nodes.map(node => node.at.y + nodeHeight(node))) - y};
}
const curve = (a: Point, b: Point) => {
  const offset = Math.max(45, Math.abs(b.x - a.x) * 0.45);
  return `M${a.x},${a.y} C${a.x + offset},${a.y} ${b.x - offset},${b.y} ${b.x},${b.y}`;
};
function outputPoint(node: GraphNode, port: string): Point {
  const index = Math.max(0, node.outputs.findIndex(output => output.name === port));
  return {x: node.at.x + width, y: node.at.y + header + (index + 0.5) * row};
}

function InspectorInput({node, port, textures, disabled, update}: {
  node: GraphNode; port: Input; textures: GraphTexture[]; disabled: boolean; update: (value?: string) => void;
}) {
  const name = portLabel(port.name);
  const unavailable = disabled || !canEditPort(node, port) || node.category === 'surfacematerial';
  if (port.source) return <div className="mxg-field" title={port.doc}>
    <span>{name} <small>{port.type}</small></span>
    <span className="mxg-connection">{port.source.node}{port.source.port ? ` · ${port.source.port}` : ''}</span>
    {!unavailable && <button onClick={() => update()}>Disconnect</button>}
  </div>;
  if (port.type === 'filename') return <label className="mxg-field" title={port.doc}>{name}
    <select aria-label={name} value={port.value} disabled={unavailable} onChange={event => update(event.target.value)}>
      {!textures.some(texture => texture.id === port.value) && <option value={port.value}>Missing texture</option>}
      {textures.map(texture => <option key={texture.id} value={texture.id}>{texture.path}</option>)}
    </select>
  </label>;
  const editable = ['float', 'integer', 'boolean', 'color3', 'color4', 'vector2', 'vector3', 'vector4', 'string'].includes(port.type);
  function commit(value: string) {
    const normalized = value.trim();
    if (normalized === port.value) return;
    const count = Number(port.type.at(-1)) || 1;
    if (!normalized && port.type !== 'string') throw Error(`Enter a ${port.type} value.`);
    if (['float', 'integer', 'color3', 'color4', 'vector2', 'vector3', 'vector4'].includes(port.type)) {
      const values = normalized.split(',').map(value => value.trim());
      if (values.length !== count || values.some(value => !value || !Number.isFinite(Number(value))) ||
          (port.type === 'integer' && !/^-?\d+$/.test(normalized))) throw Error(`Enter a ${port.type} value.`);
    }
    update(normalized);
  }
  return <div className="mxg-field" title={port.doc}>
    <label>{name} <small>{port.type}</small>
      {port.type === 'boolean' ? <select aria-label={name} value={port.value || 'false'} disabled={unavailable}
        onChange={event => update(event.target.value)}><option>false</option><option>true</option></select> :
        <input aria-label={name} key={port.value} defaultValue={port.value} readOnly={!editable || unavailable}
          onKeyDown={event => {if (event.key === 'Enter') event.currentTarget.blur();}}
          onBlur={event => {
            event.currentTarget.setCustomValidity('');
            if (!editable || unavailable) return;
            try {commit(event.currentTarget.value);} catch (error) {
              event.currentTarget.setCustomValidity((error as Error).message);
              event.currentTarget.reportValidity();
            }
          }}/>}
    </label>
    {!unavailable && editable && port.authored && <button onClick={() => update()}>Reset</button>}
  </div>;
}

export function MxGraphEditor(props: Props) {
  const {xml, definitions, textures, disabled, onChange, onError, thumbnail, inspectorHost, onShowSurface} = props;
  const model = useMemo(() => {
    try {return {nodes: readGraph(xml, definitions), comments: readCommentBoxes(xml), error: ''};}
    catch (error) {return {nodes: [], comments: [], error: (error as Error).message};}
  }, [xml, definitions]);
  const [view, setView] = useState<View>(initialView);
  const [selected, setSelected] = useState(new Set<string>());
  const [dragging, setDragging] = useState<Map<string, Point>>();
  const [box, setBox] = useState<{a: Point; b: Point}>();
  const [pending, setPending] = useState<Endpoint>();
  const [cursor, setCursor] = useState<Point>();
  const [search, setSearch] = useState<Search>();
  const [library, setLibrary] = useState<'nodes'|'parameters'|null>('nodes');
  const [libraryQuery, setLibraryQuery] = useState('');
  const [parameterType, setParameterType] = useState('float');
  const [snap, setSnap] = useState(true);
  const [thumb, setThumb] = useState<{id: string; url: string}>();
  const [commentMove, setCommentMove] = useState<CommentBox>();
  const commentDrag = useRef<{box: CommentBox; from: Point} | undefined>(undefined);
  const gesture = useRef<Gesture | undefined>(undefined);
  const clipboard = useRef<string[]>([]);
  const pointer = useRef<Point | undefined>(undefined);
  const canvas = useRef<HTMLDivElement>(null);
  const wire = useRef<Endpoint | undefined>(undefined);
  const layout = model.nodes.map(node => ({...node, at: dragging?.get(node.id) ?? node.at}));
  const selectedNodes = model.nodes.filter(node => selected.has(node.id));
  const focused = selectedNodes.length === 1 ? selectedNodes[0] : undefined;
  const textureId = focused?.inputs.find(port => port.type === 'filename')?.value;
  const focusedTexture = textures.find(texture => texture.id === textureId);
  const surface = model.nodes.find(node => node.required && node.category === 'standard_surface');
  const diffuseAsWeight = focused?.category === 'image' && focusedTexture?.texture?.format === 1 &&
    surface?.inputs.some(port => port.name === 'base' && port.source?.node === focused.id);
  const isBaseColor = focused?.category === 'image' &&
    surface?.inputs.some(port => port.name === 'base_color' && port.source?.node === focused.id);
  const sharedMetalSource=surface?.inputs.find(port=>port.name==='metalness')?.source?.node;
  const linkedMetalAndRough=!!sharedMetalSource&&sharedMetalSource===surface?.inputs.find(port=>port.name==='specular_roughness')?.source?.node;
  const area = bounds(layout);
  const byId = new Map(layout.map(node => [node.id, node]));
  const compatible = useMemo(() => {
    const result = new Set<string>();
    if (pending) for (const node of model.nodes) for (const port of nodeInputs(node)) {
      if (!linkIssue(model.nodes, pending, {node: node.id, port: port.name})) result.add(node.id + '/' + port.name);
    }
    return result;
  }, [model.nodes, pending]);

  useEffect(() => {
    if (!textureId || !textures.some(texture => texture.id === textureId)) return;
    let active = true;
    void thumbnail(textureId).then(url => {if (active && url) setThumb({id: textureId, url});}).catch(() => {});
    return () => {active = false;};
  }, [textureId, thumbnail, textures]);
  useEffect(() => {
    const element = canvas.current;
    if (!element) return;
    function wheel(event: WheelEvent) {
      event.preventDefault();
      const rect = element!.getBoundingClientRect();
      const at = {x: event.clientX - rect.left, y: event.clientY - rect.top};
      setView(current => {
        const zoom = clamp(current.zoom * Math.exp(-event.deltaY * 0.0015), 0.15, 2.2);
        const anchor = graphPoint(at, current);
        return {zoom, x: at.x - anchor.x * zoom, y: at.y - anchor.y * zoom};
      });
    }
    element.addEventListener('wheel', wheel, {passive: false});
    return () => element.removeEventListener('wheel', wheel);
  }, [model.error]);
  useEffect(() => {
    if (!canvas.current || !model.nodes.length) return;
    fit(bounds(model.nodes));
  }, []);

  function local(event: {clientX: number; clientY: number}) {
    const rect = canvas.current!.getBoundingClientRect();
    return {x: event.clientX - rect.left, y: event.clientY - rect.top};
  }
  function center(at: Point, zoom = view.zoom) {
    const {clientWidth, clientHeight} = canvas.current!;
    setView({zoom, x: clientWidth / 2 - at.x * zoom, y: clientHeight / 2 - at.y * zoom});
  }
  function fit(target = area) {
    const element = canvas.current;
    if (!element) return;
    center({x: target.x + target.width / 2, y: target.y + target.height / 2},
      clamp(Math.min((element.clientWidth - 85) / target.width, (element.clientHeight - 72) / target.height), 0.15, 1.2));
  }
  function update(work: () => string) {
    if (disabled) return;
    try {onChange(work()); onError('');}
    catch (error) {onError((error as Error).message);}
  }
  function aligned(mode: 'left' | 'top' | 'distribute') {
    const sorted = [...selectedNodes].sort((a, b) => a.at.x - b.at.x);
    const left = sorted[0].at.x, top = Math.min(...sorted.map(node => node.at.y));
    const gap = (sorted.at(-1)!.at.x - left) / (sorted.length - 1);
    update(() => moveNodes(xml, new Map(sorted.map((node, index) => [node.id, {
      x: mode === 'left' ? left : mode === 'distribute' ? left + index * gap : node.at.x,
      y: mode === 'top' ? top : node.at.y,
    }]))));
  }
  function clean() {
    const used = new Set<string>();
    function retain(node: GraphNode) {
      if (used.has(node.id)) return;
      used.add(node.id);
      for (const port of node.inputs) {
        const source = port.source && byId.get(port.source.node);
        if (source) retain(source);
      }
    }
    model.nodes.filter(node => node.required).forEach(retain);
    const unused = model.nodes.filter(node => !used.has(node.id));
    if (unused.length && window.confirm(`Remove ${unused.length} unconnected ${unused.length === 1 ? 'node' : 'nodes'}?`)) {
      update(() => deleteNodes(xml, model.nodes, new Set(unused.map(node => node.id))));
      setSelected(new Set());
    }
  }
  function begin(event: ReactPointerEvent, node?: GraphNode) {
    if (event.button !== 0 && event.button !== 1) return;
    if (disabled) return;
    const kind = event.button === 1 || event.altKey ? 'pan' : node ? 'move' : 'select';
    if (!node && event.target !== canvas.current) return;
    event.preventDefault(); event.stopPropagation();
    canvas.current!.focus({preventScroll: true});
    if (pending) setPending(undefined);
    setSearch(undefined);
    let selection = selected;
    if (node && kind === 'move') {
      selection = event.shiftKey ? new Set(selected) : new Set(selected.has(node.id) ? selected : [node.id]);
      if (event.shiftKey) selection.has(node.id) ? selection.delete(node.id) : selection.add(node.id);
      setSelected(selection);
    } else if (kind === 'select' && !event.shiftKey) setSelected(new Set());
    gesture.current = {kind, from: local(event), view, additive: event.shiftKey, moved: false,
      positions: new Map(model.nodes.filter(item => selection.has(item.id)).map(item => [item.id, item.at]))};
    canvas.current!.setPointerCapture(event.pointerId);
  }
  function move(event: ReactPointerEvent) {
    const at = local(event), active = gesture.current;
    pointer.current = at;
    if (pending || wire.current) setCursor(graphPoint(at, view));
    if (commentDrag.current) {
      const {box, from} = commentDrag.current;
      setCommentMove({...box, x: box.x + (at.x - from.x) / view.zoom, y: box.y + (at.y - from.y) / view.zoom});
      return;
    }
    if (!active) return;
    const delta = subtract(at, active.from);
    if (Math.hypot(delta.x, delta.y) < 3 && !active.moved) return;
    active.moved = true;
    if (active.kind === 'pan') setView({...active.view, x: active.view.x + delta.x, y: active.view.y + delta.y});
    if (active.kind === 'select') setBox({a: active.from, b: at});
    if (active.kind === 'move') {
      const values = new Map<string, Point>();
      const anchor = active.positions.values().next().value;
      const offset = (distance: number, base: number) => {
        const units = distance / active.view.zoom;
        return snap ? Math.round((base + units) / 16) * 16 - base : units;
      };
      if (!anchor) return;
      const dx = offset(delta.x, anchor.x), dy = offset(delta.y, anchor.y);
      for (const [id, start] of active.positions) values.set(id, {x: start.x + dx, y: start.y + dy});
      setDragging(values);
    }
  }
  function join(from: Endpoint, to: Endpoint) {
    const issue = linkIssue(model.nodes, from, to);
    if (issue) {
      onError(issue);
      return;
    }
    update(() => connect(xml, model.nodes, from, to));
    setPending(undefined);
  }
  function end(event: ReactPointerEvent, cancel = false) {
    if (commentDrag.current) {
      commentDrag.current = undefined;
      if (!cancel && commentMove) update(() => writeCommentBox(xml, commentMove));
      setCommentMove(undefined);
      return;
    }
    const from = wire.current;
    wire.current = undefined;
    if (from && !cancel) {
      const hit = document.elementFromPoint(event.clientX, event.clientY)?.closest<HTMLElement>('[data-mx-input]');
      if (hit?.dataset.mxNode && hit.dataset.mxInput) join(from, {node: hit.dataset.mxNode, port: hit.dataset.mxInput});
    }
    const active = gesture.current;
    gesture.current = undefined;
    if (!cancel && active?.moved && dragging?.size) update(() => moveNodes(xml, dragging));
    if (!cancel && active?.moved && box) {
      const a = graphPoint(box.a, view), b = graphPoint(box.b, view);
      const selection = active.additive ? new Set(selected) : new Set<string>();
      for (const node of layout) {
        if (node.at.x < Math.max(a.x, b.x) && node.at.x + width > Math.min(a.x, b.x) &&
            node.at.y < Math.max(a.y, b.y) && node.at.y + nodeHeight(node) > Math.min(a.y, b.y)) selection.add(node.id);
      }
      setSelected(selection);
    }
    setDragging(undefined); setBox(undefined);
    if (cancel) setPending(undefined);
  }
  function add(definition: Definition, at: Point, texture?: string, parameter=false) {
    update(() => {
      const origin = graphPoint(at, view);
      const height = header + (definition.inputs.length + definition.outputs.length) * row + 7;
      const originX = snap ? Math.round(origin.x / 16) * 16 : origin.x;
      const originY = snap ? Math.round(origin.y / 16) * 16 : origin.y;
      let position = {x: originX, y: originY};
      const overlaps = (point: Point) => layout.some(node => point.x < node.at.x + width + 18 &&
        point.x + width + 18 > node.at.x && point.y < node.at.y + nodeHeight(node) + 18 &&
        point.y + height + 18 > node.at.y);
      for (let index = 1; index <= layout.length && overlaps(position); index++) {
        position = {x: originX - (index % 3) * 224, y: originY + Math.floor(index / 3) * 240};
      }
      const result = insertNode(xml, definition, position, texture, parameter);
      setSelected(new Set([result.id])); setSearch(undefined); setPending(undefined);
      const element = canvas.current!;
      if (position.x * view.zoom + view.x < 10 || position.y * view.zoom + view.y < 10 ||
          (position.x + width) * view.zoom + view.x > element.clientWidth ||
          (position.y + height) * view.zoom + view.y > element.clientHeight) {
        center({x: position.x + width / 2, y: position.y + Math.min(height, 300) / 2});
      }
      queueMicrotask(() => canvas.current?.focus());
      return result.xml;
    });
  }
  function openSearch(kind: Search['kind'], at?: Point) {
    const element = canvas.current;
    if (disabled || !element) return;
    setSearch({kind, at: at ?? {x: element.clientWidth / 2, y: element.clientHeight / 2}, query: ''});
  }
  const matches = (search?.query.trim().toLowerCase() ?? '').split(/\s+/).filter(Boolean);
  const includes = (text: string) => matches.every(term => text.toLowerCase().includes(term));
  const palette = definitions.filter(definition => canInsert(definition) &&
    (definition.category !== 'image' || definition.id === 'ND_image_color3') &&
    includes(`${title(definition.category)} ${definition.type} ${definition.id} ${definition.group}`));
  const found = layout.filter(node => includes(`${node.id} ${title(node.category)}`));
  const sourceNode = pending && byId.get(pending.node);
  const libraryNodes = definitions.filter(definition=>canInsert(definition)&&
    (definition.category!=='image'||definition.id==='ND_image_color3')&&
    `${title(definition.category)} ${definition.group} ${definition.type}`.toLowerCase().includes(libraryQuery.toLowerCase().trim()));
  const parameterNodes = layout.filter(node=>node.parameterName);
  function focusNode(node:GraphNode){
    setSelected(new Set([node.id]));
    center({x:node.at.x+width/2,y:node.at.y+nodeHeight(node)/2});
    canvas.current?.focus();
  }
  function libraryAdd(definition:Definition,parameter=false){
    const element=canvas.current;
    if(!element)return;
    const at={x:element.clientWidth/2,y:element.clientHeight/2};
    if(definition.category==='image')setSearch({kind:'add',at,query:'',image:definition});
    else add(definition,at,undefined,parameter);
  }

  if (model.error) return <section className="mxg-error" role="status">{model.error}</section>;
  return <div className="mxg-workspace">
    <div className="mxg-toolbar">
      <button disabled={disabled} onClick={() => openSearch('add')}>Add Node</button>
      <button disabled={disabled} onClick={() => {
        const target = selectedNodes.length ? bounds(selectedNodes) : {...graphPoint({x: 70, y: 65}, view), width: 235, height: 108};
        update(() => writeCommentBox(xml, {x: target.x - 16, y: target.y - 40,
          width: target.width + 32, height: target.height + 54, title: 'Comment'}));
      }}>Comment Box</button>
      <button disabled={disabled} onClick={() => openSearch('find')}>Find</button>
      <button onClick={() => fit()}>Fit</button>
      <label><input type="checkbox" checked={snap} onChange={event => setSnap(event.target.checked)}/> Snap</label>
      <details className="mxg-arrange"><summary>Arrange</summary><div>
        <button disabled={disabled || selectedNodes.length < 2} onClick={() => aligned('left')}>Align Left</button>
        <button disabled={disabled || selectedNodes.length < 2} onClick={() => aligned('top')}>Align Top</button>
        <button disabled={disabled || selectedNodes.length < 3} onClick={() => aligned('distribute')}>Distribute</button>
        <button disabled={disabled} onClick={clean}>Remove Unused</button>
      </div></details>
      <button aria-pressed={library==='nodes'} onClick={()=>setLibrary(value=>value==='nodes'?null:'nodes')}>Palette</button>
      <button aria-pressed={library==='parameters'} onClick={()=>setLibrary(value=>value==='parameters'?null:'parameters')}>Parameters</button>
    </div>
    <div className={library?'mxg-body mxg-library-open':'mxg-body'}>
      <div ref={canvas} className="mxg-canvas" tabIndex={0} role="region" aria-label="MaterialX node graph"
        style={{'--grid-step': `${32 * view.zoom}px`, '--grid-x': `${view.x}px`, '--grid-y': `${view.y}px`} as CSSProperties}
        onPointerDown={event => begin(event)} onPointerMove={move} onPointerUp={event => end(event)}
        onPointerCancel={event => end(event, true)} onContextMenu={event => {
          event.preventDefault(); openSearch('add', local(event));
        }} onKeyDown={event => {
          if (event.target !== canvas.current || disabled) return;
          const key = event.key.toLowerCase(), modifier = event.ctrlKey || event.metaKey;
          if (key === 'escape') {setPending(undefined); setSearch(undefined); return;}
          if (key === 'home' || key === 'f' && !modifier) {event.preventDefault(); fit(); return;}
          if (key === 'f' && modifier) {event.preventDefault(); openSearch('find'); return;}
          if (key === 'delete' || key === 'backspace') {
            event.preventDefault(); update(() => deleteNodes(xml, model.nodes, selected)); return;
          }
          if (!modifier) return;
          if (key === 'a') {event.preventDefault(); setSelected(new Set(layout.map(node => node.id)));}
          if (key === 'c') {event.preventDefault(); clipboard.current = copyNodes(xml, model.nodes, selected);}
          if (key === 'v' || key === 'd') {
            event.preventDefault();
            const copied = key === 'd' ? copyNodes(xml, model.nodes, selected) : clipboard.current;
            const first = bounds(selectedNodes);
            const at = key === 'd' ? {x: first.x + 32, y: first.y + 32} :
              graphPoint(pointer.current ?? {x: 120, y: 100}, view);
            update(() => {
              const result = pasteNodes(xml, copied, at);
              setSelected(new Set(result.ids)); return result.xml;
            });
          }
        }}>
        <div className="mxg-plane" style={{transform: `translate(${view.x}px,${view.y}px) scale(${view.zoom})`}}>
          {model.comments.map(comment => {
            const box = commentMove?.id === comment.id ? commentMove : comment;
            return <section key={box.id} className="mxg-comment" style={{left: box.x, top: box.y, width: box.width, height: box.height}}>
              <header>
                <button disabled={disabled} aria-label="Move comment" title="Drag to move comment"
                  onPointerDown={event => {
                    if (event.button !== 0 || disabled) return;
                    event.preventDefault(); event.stopPropagation();
                    commentDrag.current = {box, from: local(event)};
                    canvas.current!.setPointerCapture(event.pointerId);
                  }}>↔</button>
                <input key={box.title} aria-label="Comment title" maxLength={120} disabled={disabled} defaultValue={box.title}
                  onKeyDown={event => {if (event.key === 'Enter') event.currentTarget.blur();}}
                  onBlur={event => {
                    const title = event.currentTarget.value.trim() || 'Comment';
                    if (title !== box.title) update(() => writeCommentBox(xml, {...box, title}));
                  }}/>
                <button disabled={disabled} aria-label="Remove comment" title="Remove comment"
                  onClick={() => update(() => removeCommentBox(xml, box.id))}>×</button>
              </header>
            </section>;
          })}
          <svg className="mxg-wires" aria-hidden="true">
            {layout.flatMap(node => nodeInputs(node).map((port, index) => {
              const source = port.source && byId.get(port.source.node);
              if (!source) return null;
              return <path key={`${node.id}/${port.name}`} data-type={port.type}
                d={curve(outputPoint(source, port.source!.port),
                  {x: node.at.x, y: node.at.y + header + (node.outputs.length + index + .5) * row})}/>;
            }))}
            {sourceNode && cursor && <path className="mxg-wire-draft" d={curve(outputPoint(sourceNode, pending!.port), cursor)}/>}
          </svg>
          {layout.map(node => <article key={node.id} className="mxg-node" data-selected={selected.has(node.id)}
            data-category={node.category} style={{left: node.at.x, top: node.at.y, width, height: nodeHeight(node)}}
            aria-label={node.id} onPointerDown={event => begin(event, node)}>
            <header title={node.definition?.doc}><strong>{node.parameterName||title(node.category)}</strong>
              <span>{node.parameterName?'Parameter · '+(parameterTypes.find(([type])=>type===node.type)?.[1]??label(node.type)):node.id}</span></header>
            {node.outputs.map(port => <button key={port.name} className="mxg-pin mxg-out" data-type={port.type}
              data-active={pending?.node === node.id && pending?.port === port.name}
              title={`${label(port.name)} · ${port.type}`} aria-label={`${node.id} output ${port.name}`} disabled={disabled}
              onPointerDown={event => {
                event.stopPropagation();
                if (event.button !== 0) return;
                const endpoint = {node: node.id, port: port.name};
                wire.current = endpoint; setPending(endpoint); setCursor(graphPoint(local(event), view));
                canvas.current!.setPointerCapture(event.pointerId);
              }} onClick={event => {
                if (event.detail === 0) setPending({node: node.id, port: port.name});
              }}><span>{port.name === 'out' ? (node.category === 'image' ? outputLabel(port.type) : label(port.type)) : portLabel(port.name)}</span><i/></button>)}
            {nodeInputs(node).map(port => <button key={port.name} className="mxg-pin mxg-in" data-type={port.type}
              data-connected={!!port.source} data-accept={compatible.has(node.id + '/' + port.name)}
              data-mx-node={node.id} data-mx-input={port.name} title={`${label(port.name)} · ${port.type}`}
              aria-label={`${node.id} input ${port.name}`} disabled={disabled || !canEditPort(node, port)}
              onPointerDown={event => event.stopPropagation()} onClick={() => {
                if (pending) join(pending, {node: node.id, port: port.name});
                else setSelected(new Set([node.id]));
              }}><i/><span>{portLabel(port.name)}</span></button>)}
            {node.category === 'image' && <div className="mxg-image-fields" onPointerDown={event => event.stopPropagation()}>
              <select aria-label={`${node.id} texture`} disabled={disabled} value={node.inputs.find(port => port.name === 'file')?.value ?? ''}
                onChange={event => {
                  const port = node.inputs.find(input => input.name === 'file');
                  if (port) update(() => editInput(xml, node, port, event.target.value));
                }}>
                {!textures.some(texture => texture.id === node.inputs.find(port => port.name === 'file')?.value) &&
                  <option value={node.inputs.find(port => port.name === 'file')?.value ?? ''}>Missing texture</option>}
                {textures.map(texture => <option key={texture.id} value={texture.id}>{texture.name}</option>)}
              </select>
              <select aria-label={`${node.id} output mode`} disabled={disabled} value={node.type} onChange={event => {
                const definition = definitions.find(item => item.id === `ND_image_${event.target.value}`);
                if (definition) update(() => changeImageOutput(xml, model.nodes, node, definition));
              }}>
                {!imageOutputs.some(mode => mode.type === node.type) && <option value={node.type}>{label(node.type)}</option>}
                {imageOutputs.map(mode => <option key={mode.type} value={mode.type}>{mode.label}</option>)}
              </select>
            </div>}
          </article>)}
        </div>
        {box && <div className="mxg-box" style={{left: Math.min(box.a.x, box.b.x), top: Math.min(box.a.y, box.b.y),
          width: Math.abs(box.a.x - box.b.x), height: Math.abs(box.a.y - box.b.y)}}/>}
        <div className="mxg-view-status">{Math.round(view.zoom * 100)}% · {selectedNodes.length ? `${selectedNodes.length} selected` : 'Middle drag to pan · Scroll to zoom'}</div>
        <svg className="mxg-minimap" aria-label="Graph minimap" role="img" width="138" height="90"
          viewBox={`${area.x - 35} ${area.y - 35} ${area.width + 70} ${area.height + 70}`}
          onPointerDown={event => event.stopPropagation()} onClick={event => {
            const svg = event.currentTarget, matrix = svg.getScreenCTM();
            if (matrix) center(new DOMPoint(event.clientX, event.clientY).matrixTransform(matrix.inverse()));
          }}>
          {layout.map(node => <rect key={node.id} x={node.at.x} y={node.at.y} width={width} height={nodeHeight(node)}
            data-selected={selected.has(node.id)} vectorEffect="non-scaling-stroke"/>)}
        </svg>
        {search && <div className="mxg-search" role="dialog" aria-label={search.kind === 'add' ? 'Add node' : 'Find node'}
          style={{left: clamp(search.at.x, 8, (canvas.current?.clientWidth ?? 300) - 245),
            top: clamp(search.at.y, 8, (canvas.current?.clientHeight ?? 300) - 285)}}
          onPointerDown={event => event.stopPropagation()} onKeyDown={event => {
            if (event.key === 'Escape') {event.stopPropagation(); setSearch(undefined); canvas.current?.focus();}
          }}>
          {search.image ? <><strong>Choose Project Texture</strong>
            <select autoFocus aria-label="Project texture" value="" onChange={event => add(search.image!, search.at, event.target.value)}>
              <option value="" disabled>{textures.length ? 'Select a texture' : 'Import a texture in Content Browser'}</option>
              {textures.map(texture => <option key={texture.id} value={texture.id}>{texture.path}</option>)}
            </select><button onClick={() => setSearch({...search, image: undefined})}>Back</button></> : <>
            <input autoFocus aria-label={search.kind === 'add' ? 'Search node library' : 'Find in graph'}
              placeholder={search.kind === 'add' ? 'Search nodes…' : 'Find in graph…'} value={search.query}
              onChange={event => setSearch({...search, query: event.target.value})}/>
            <div className="mxg-results">
              {search.kind === 'add' ? palette.map(definition => <button key={definition.id} title={definition.doc}
                onClick={() => definition.inputs.some(port => port.type === 'filename') ? setSearch({...search, image: definition}) : add(definition, search.at)}>
                {title(definition.category)} <small>{definition.category === 'image' ? 'Choose a project image and output mode' :
                  definition.category === 'separate4' ? 'Red, green, blue and alpha outputs' :
                  `${label(definition.type)} · ${label(definition.group)}`}</small></button>) :
                found.map(node => <button key={node.id} onClick={() => {
                  setSelected(new Set([node.id])); center({x: node.at.x + width / 2, y: node.at.y + nodeHeight(node) / 2});
                  setSearch(undefined); canvas.current?.focus();
                }}>{node.id} <small>{title(node.category)}</small></button>)}
              {(search.kind === 'add' ? palette : found).length === 0 && <p>No matching nodes</p>}
            </div></>}
        </div>}
      </div>
      {library&&<aside className="mxg-library" aria-label={library==='nodes'?'Node palette':'Material parameters'}>
        <div className="te-panel-title">{library==='nodes'?'Palette':'Parameters'}</div>
        {library==='nodes'?<>
          <div className="mxg-library-tools"><input aria-label="Filter palette" placeholder="Search expressions"
            value={libraryQuery} onChange={event=>setLibraryQuery(event.target.value)}/></div>
          <div className="mxg-library-results">
            {libraryNodes.map(definition=><button key={definition.id} disabled={disabled} onClick={()=>libraryAdd(definition)}>
              {title(definition.category)} <small>{definition.category==='image'?'Texture':label(definition.type)}</small>
            </button>)}
          </div>
        </>:<>
          <div className="mxg-library-tools"><select aria-label="Parameter type" value={parameterType}
            onChange={event=>setParameterType(event.target.value)}>
            {parameterTypes.map(([type,label])=><option value={type} key={type}>{label}</option>)}
          </select><button disabled={disabled} onClick={()=>{
            const definition=definitions.find(item=>item.id===`ND_constant_${parameterType}`);
            if(definition)libraryAdd(definition,true);
          }}>Add parameter</button></div>
          <div className="mxg-library-results">{parameterNodes.map(node=>
            <button key={node.id} onClick={()=>focusNode(node)}>{node.parameterName}<small>{label(node.type)}</small></button>)}
            {!parameterNodes.length&&<p>Add a named value and connect its output to any compatible inputs.</p>}
          </div>
        </>}
      </aside>}
      {inspectorHost&&createPortal(<aside className="mxg-inspector" aria-label="Node details">
        <div className="te-panel-title">Node Details</div>
        {focused ? <><header><strong>{focused.parameterName||title(focused.category)}</strong><span>{focused.id}</span></header>
          {focused.parameterName&&<label className="mxg-field">
            Name
            <input key={focused.parameterName} aria-label="Parameter name" defaultValue={focused.parameterName} disabled={disabled}
              onKeyDown={event=>{
                if(event.key!=='Enter')return;
                const name=event.currentTarget.value;
                if(name!==focused.parameterName)update(()=>renameParameter(xml,focused.id,name));
              }}
              onBlur={event=>{
                const name=event.currentTarget.value;
                if(name!==focused.parameterName)update(()=>renameParameter(xml,focused.id,name));
              }}/>
          </label>}
          {focused.category === 'image' && <>
            {focusedTexture && <div className="mxg-texture-asset">
              {thumb?.id === textureId && thumb && <img className="mxg-texture" src={thumb.url} alt="Texture thumbnail"/>}
              <div><strong>{focusedTexture.name.replace(/\.stratumtexture$/i,'')}</strong>
                <small>{focusedTexture.texture?.format===1?'sRGB color':focusedTexture.texture?.format===2?'Linear data':'Linear HDR'}</small></div>
            </div>}
            {diffuseAsWeight && <p className="mxg-image-note">This color texture is connected to Base Weight. Connect it to Base Color to see its RGB values.</p>}
            {!diffuseAsWeight&&focusedTexture?.texture?.format===1&&['float','vector3'].includes(focused.type)&&
              <p className="mxg-image-note">This output reads the original values as linear data.</p>}
            {focusedTexture && !isBaseColor && <button className="mxg-image-action" disabled={disabled} onClick={() => {
              const definition=definitions.find(item => item.id === 'ND_image_color3');
              if (definition) update(() => useImageAsBaseColor(xml, model.nodes, focused, definition));
            }}>Use as Base Color</button>}
          </>}
          {focused.category === 'image' ? <>
            {focused.inputs.filter(port=>port.name==='texcoord'&&port.source).map(port=> <InspectorInput key={port.name}
              node={focused} port={port} textures={textures} disabled={disabled} update={value=>update(()=>editInput(xml,focused,port,value))}/>)}
            <details className="mxg-advanced"><summary>Image inputs</summary>
              {focused.inputs.filter(port=>port.name!=='file'&&!(port.name==='texcoord'&&port.source)).map(port=>
                <InspectorInput key={port.name} node={focused} port={port} textures={textures} disabled={disabled}
                  update={value=>update(()=>editInput(xml,focused,port,value))}/>)}
            </details>
          </> : focused.inputs.map(port => <InspectorInput key={`${focused.id}/${port.name}`} node={focused} port={port} textures={textures}
              disabled={disabled} update={value => update(() => editInput(xml, focused, port, value))}/>)}
        </> : <><p>{selectedNodes.length ? `${selectedNodes.length} nodes selected.` : 'Select a node to edit its inputs.'}</p>
          {!selectedNodes.length&&linkedMetalAndRough&&<p className="mxg-image-note">Metallic and Roughness use the same source.</p>}
          {!selectedNodes.length&&<button className="mxg-image-action" onClick={onShowSurface}>Surface properties</button>}</>}
      </aside>,inspectorHost)}
    </div>
  </div>;
}
