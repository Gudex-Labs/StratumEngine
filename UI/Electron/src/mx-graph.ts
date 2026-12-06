export type Point = {x: number; y: number};
export type Port = {name: string; type: string; value: string; doc: string};
export type Definition = {id: string; category: string; group: string; type: string; version: string;
  defaultVersion: boolean; doc: string; inputs: Port[]; outputs: Port[]};
export type Endpoint = {node: string; port: string};
export type Input = Port & {source?: Endpoint; authored: boolean};
export type GraphNode = {id: string; category: string; type: string; at: Point;
  definition?: Definition; inputs: Input[]; outputs: Port[]; required: boolean; parameterName?: string};
export type CommentBox = Point & {id: string; width: number; height: number; title: string};

const capacity = 128;
const canvasLimit = 30_000;
const unsupportedSurfaceInputs = new Set(['opacity', 'transmission', 'subsurface', 'thin_walled']);
const upstreamNodes = new Set([
  'ND_constant_float', 'ND_constant_color3', 'ND_constant_color4', 'ND_constant_integer', 'ND_constant_boolean',
  'ND_constant_vector2', 'ND_constant_vector3', 'ND_constant_vector4',
  'ND_image_float', 'ND_image_color3', 'ND_image_color4', 'ND_image_vector3',
  'ND_normalmap_float', 'ND_texcoord_vector2', 'ND_extract_color4', 'ND_separate4_color4',
  'ND_convert_color4_color3', 'ND_add_float', 'ND_add_color3', 'ND_multiply_float',
  'ND_multiply_color3', 'ND_multiply_color3FA', 'ND_mix_float', 'ND_mix_color3',
  'ND_invert_float', 'ND_clamp_float', 'ND_dot_float', 'ND_dot_color3', 'ND_dot_color4',
  'ND_dot_vector2', 'ND_dot_vector3',
]);
export const canInsert = (definition: Definition) => upstreamNodes.has(definition.id);
export const imageOutputs = [
  {type: 'color3', label: 'Color (RGB)'},
  {type: 'color4', label: 'Color + Alpha (RGBA)'},
  {type: 'float', label: 'Grayscale data'},
  {type: 'vector3', label: 'Normal or vector data'},
] as const;
export const parameterTypes = [
  ['float', 'Scalar'], ['color3', 'Color'], ['color4', 'Color + Alpha'], ['boolean', 'Boolean'],
  ['integer', 'Integer'], ['vector2', 'Vector 2'], ['vector3', 'Vector 3'], ['vector4', 'Vector 4'],
] as const;
export const canEditPort = (node: GraphNode, port: Port) => node.category !== 'standard_surface' ||
  !unsupportedSurfaceInputs.has(port.name);

const elements = (owner: Element) => Array.from(owner.children);
const attr = (element: Element, name: string) => element.getAttribute(name) ?? '';
const coordinates = (value: number) => Math.round(Math.min(canvasLimit, Math.max(-canvasLimit, value)));
function position(node: Element): Point | undefined {
  if (!node.hasAttribute('xpos') || !node.hasAttribute('ypos')) return;
  const x = Number(attr(node, 'xpos')), y = Number(attr(node, 'ypos'));
  if (Number.isFinite(x) && Number.isFinite(y)) return {x: coordinates(x), y: coordinates(y)};
}
function setPosition(node: Element, at: Point) {
  node.setAttribute('xpos', String(coordinates(at.x)));
  node.setAttribute('ypos', String(coordinates(at.y)));
}
function open(xml: string) {
  const doc = new DOMParser().parseFromString(xml, 'application/xml');
  const root = doc.documentElement;
  if (doc.doctype || doc.querySelector('parsererror') || root.localName !== 'materialx' ||
      attr(root, 'version') !== '1.39') throw Error('Open a valid MaterialX 1.39 document in the XML tab.');
  const nodes = new Map(elements(root).map(node => [attr(node, 'name'), node]));
  if (nodes.size !== root.children.length || nodes.has('') || nodes.size > capacity ||
      [...nodes.values()].some(node => node.localName === 'nodegraph' ||
        elements(node).some(port => port.localName !== 'input')))
    throw Error('The graph view requires a flat document with uniquely named nodes.');
  function node(id: string) {
    const found = nodes.get(id);
    if (!found) throw Error(`Node ${id} is missing.`);
    return found;
  }
  return {doc, root, nodes, node};
}
const finish = ({doc}: {doc: Document}) => new XMLSerializer().serializeToString(doc);
const authoredInputs = (node: Element) => elements(node).filter(child => child.localName === 'input');
const findInput = (node: Element, name: string) => authoredInputs(node).find(child => attr(child, 'name') === name);
const boxPrefix = 'stratum-box ';

function commentBoxes(root: Element) {
  const boxes = new Map<string, {element: Comment; box: CommentBox}>();
  for (const element of root.childNodes) {
    if (!(element instanceof Comment) || !element.data.startsWith(boxPrefix)) continue;
    try {
      const [id, x, y, width, height, title] = JSON.parse(element.data.slice(boxPrefix.length));
      if (typeof id !== 'string' || !/^box\d+$/.test(id) || typeof title !== 'string' ||
          ![x, y, width, height].every(Number.isFinite) || width < 80 || height < 32) continue;
      boxes.set(id, {element, box: {id, x, y, width, height, title}});
    } catch {/* Preserve comments authored outside the graph editor. */}
  }
  return boxes;
}
export function readCommentBoxes(xml: string) {
  return [...commentBoxes(open(xml).root).values()].map(entry => entry.box);
}
export function writeCommentBox(xml: string, box: Omit<CommentBox, 'id'> & {id?: string}) {
  const context = open(xml);
  const boxes = commentBoxes(context.root);
  if (!box.id && boxes.size >= 32) throw Error('A material can contain up to 32 comment boxes.');
  let index = 1;
  while (boxes.has('box' + index)) index++;
  const id = box.id ?? 'box' + index;
  const title = JSON.stringify(box.title.trim().slice(0, 120) || 'Comment').replace(/-/g, '\\u002d');
  const values = [id, coordinates(box.x), coordinates(box.y), coordinates(box.width), coordinates(box.height)];
  // Escaped hyphens keep arbitrary titles valid in an XML comment.
  const data = boxPrefix + JSON.stringify(values).slice(0, -1) + ',' + title + ']';
  const existing = boxes.get(id);
  if (existing) existing.element.data = data;
  else context.root.append(context.doc.createComment(data));
  return finish(context);
}
export function removeCommentBox(xml: string, id: string) {
  const context = open(xml);
  commentBoxes(context.root).get(id)?.element.remove();
  return finish(context);
}

function chooseDefinition(node: Element, definitions: Definition[]) {
  const explicit = attr(node, 'nodedef');
  if (explicit) return definitions.find(definition => definition.id === explicit);
  const version = attr(node, 'version');
  const matches = definitions.filter(definition => definition.category === node.localName &&
    definition.type === attr(node, 'type') && (!version || definition.version === version));
  return matches.find(definition => definition.defaultVersion) ?? matches[0];
}

export function readGraph(xml: string, definitions: Definition[]): GraphNode[] {
  const {nodes} = open(xml);
  const required = new Set<string>();
  const columns = new Map<string, number>();
  const rows = new Map<number, number>();
  function rank(id: string, column: number, active: Set<string>) {
    const node = nodes.get(id);
    if (!node || active.has(id) || (columns.get(id) ?? -1) >= column) return;
    columns.set(id, column);
    const path = new Set(active).add(id);
    authoredInputs(node).forEach(port => rank(attr(port, 'nodename'), column + 1, path));
  }
  for (const [id, node] of nodes) {
    if (node.localName !== 'surfacematerial') continue;
    required.add(id);
    const surface = findInput(node, 'surfaceshader');
    if (surface) required.add(attr(surface, 'nodename'));
    rank(id, 0, new Set());
  }
  return [...nodes].map(([id, node]) => {
    const definition = chooseDefinition(node, definitions);
    const column = columns.get(id) ?? 2;
    const row = rows.get(column) ?? 0;
    rows.set(column, row + 1);
    const type = attr(node, 'type');
    const declared = new Map((definition?.inputs ?? []).map(port => [port.name, port]));
    for (const element of authoredInputs(node)) {
      const name = attr(element, 'name');
      if (!declared.has(name)) declared.set(name, {name, type: attr(element, 'type'), value: '', doc: ''});
    }
    const inputs = [...declared.values()].map(port => {
      const element = findInput(node, port.name);
      const upstream = element && attr(element, 'nodename');
      return {...port, value: element?.getAttribute('value') ?? port.value, authored: !!element,
        source: upstream && element ? {node: upstream, port: attr(element, 'output')} : undefined};
    });
    const outputs = node.localName === 'surfacematerial' ? [] : definition?.outputs ??
      (type === 'multioutput' ? [] : [{name: 'out', type, value: '', doc: ''}]);
    return {id, category: node.localName, type, definition, inputs, outputs, required: required.has(id),
      parameterName: node.localName==='constant'&&attr(node,'uifolder')==='Parameters'?attr(node,'uiname'):undefined,
      at: position(node) ?? {x: 600 - column * 260, y: 80 + row * 335}};
  });
}

function uniqueName(taken: Map<string, Element>, prefix: string) {
  const stem = prefix.slice(0, 52);
  let name = stem;
  for (let i = 1; taken.has(name); i++) name = `${stem}_${i}`;
  return name;
}
function uniqueParameterName(nodes: Iterable<Element>, prefix:string) {
  const taken=new Set([...nodes].filter(node=>attr(node,'uifolder')==='Parameters')
    .map(node=>attr(node,'uiname').toLowerCase()));
  let name=prefix;
  for(let suffix=2;taken.has(name.toLowerCase());suffix++)name=`${prefix.slice(0,72)} ${suffix}`;
  return name;
}
export function insertNode(xml: string, definition: Definition, at: Point, texture?: string, parameter=false) {
  if (!canInsert(definition)) throw Error('This NodeDef is unavailable in the current render profile.');
  const context = open(xml);
  if (context.nodes.size >= capacity) throw Error('A material can contain up to 128 nodes.');
  const id = uniqueName(context.nodes, parameter ? 'parameter' : definition.category);
  const node = context.doc.createElement(definition.category);
  node.setAttribute('name', id);
  node.setAttribute('type', definition.type);
  node.setAttribute('nodedef', definition.id);
  if (parameter) {
    if (definition.category !== 'constant') throw Error('A parameter needs a supported constant type.');
    node.setAttribute('uifolder','Parameters');
    node.setAttribute('uiname',uniqueParameterName(context.nodes.values(),'Parameter'));
  }
  setPosition(node, at);
  for (const port of definition.inputs.filter(input => input.type === 'filename')) {
    if (!texture) throw Error('Choose a project texture for this node.');
    writeInput(node, port, {value: texture});
  }
  context.root.append(node);
  return {xml: finish(context), id};
}

export function renameParameter(xml: string, id: string, value: string) {
  const context = open(xml);
  const node = context.node(id);
  const name = value.trim();
  if (node.localName !== 'constant' || attr(node,'uifolder')!=='Parameters' || !name || name.length>80)
    throw Error('Enter a parameter name up to 80 characters.');
  if ([...context.nodes.values()].some(other=>other!==node&&attr(other,'uifolder')==='Parameters'&&
      attr(other,'uiname').toLowerCase()===name.toLowerCase())) throw Error('A parameter with that name already exists.');
  node.setAttribute('uiname',name);
  return finish(context);
}

function writeInput(node: Element, port: Port, values: Record<string, string>) {
  let element = findInput(node, port.name);
  if (!element) {
    element = node.ownerDocument.createElement('input');
    element.setAttribute('name', port.name);
    element.setAttribute('type', port.type);
    node.append(element);
  }
  for (const key of ['value', 'nodename', 'output']) element.removeAttribute(key);
  for (const [key, value] of Object.entries(values)) element.setAttribute(key, value);
}

export function linkIssue(nodes: GraphNode[], from: Endpoint, to: Endpoint): string {
  const source = nodes.find(node => node.id === from.node);
  const target = nodes.find(node => node.id === to.node);
  const output = source?.outputs.find(port => port.name === from.port);
  const input = target?.inputs.find(port => port.name === to.port);
  if (!source || !target || !output || !input) return 'Choose an output and an input.';
  if (!canEditPort(target, input) || input.type === 'filename') return 'This input is unavailable for connections.';
  if (output.type !== input.type) return `Connect a ${input.type} output to ${input.name}.`;
  if (target.category === 'surfacematerial' && source.category !== 'standard_surface')
    return 'The material output requires a Standard Surface shader.';
  const visited = new Set<string>();
  function reachesTarget(id: string): boolean {
    if (id === to.node) return true;
    if (visited.has(id)) return false;
    visited.add(id);
    return !!nodes.find(node => node.id === id)?.inputs.some(port => port.source && reachesTarget(port.source.node));
  }
  return reachesTarget(from.node) ? 'This connection would create a cycle.' : '';
}

export function connect(xml: string, nodes: GraphNode[], from: Endpoint, to: Endpoint) {
  const issue = linkIssue(nodes, from, to);
  if (issue) throw Error(issue);
  const source = nodes.find(node => node.id === from.node)!;
  const port = nodes.find(node => node.id === to.node)!.inputs.find(input => input.name === to.port)!;
  const context = open(xml);
  const values: Record<string, string> = {nodename: from.node};
  if (source.type === 'multioutput') values.output = from.port;
  writeInput(context.node(to.node), port, values);
  return finish(context);
}

export function editInput(xml: string, node: GraphNode, port: Port, value?: string) {
  if (!canEditPort(node, port)) throw Error('This input requires a render pipeline that is not yet available.');
  if (node.category === 'surfacematerial') throw Error('Keep the Standard Surface connected to the material output.');
  if (port.type === 'filename' && !value) throw Error('Image nodes require a project texture.');
  const context = open(xml);
  const element = context.node(node.id);
  if (value === undefined) findInput(element, port.name)?.remove();
  else writeInput(element, port, {value});
  return finish(context);
}

function updateImageDefinition(element: Element, definition: Definition) {
  element.setAttribute('type', definition.type);
  element.setAttribute('nodedef', definition.id);
  element.removeAttribute('version');
  for (const input of authoredInputs(element)) {
    if (!definition.inputs.some(port => port.name === attr(input, 'name') && port.type === attr(input, 'type')))
      input.remove();
  }
}

export function changeImageOutput(xml: string, nodes: GraphNode[], node: GraphNode, definition: Definition) {
  if (node.category !== 'image' || definition.category !== 'image' || !canInsert(definition))
    throw Error('Choose an output supported by Image Texture.');
  if (node.type === definition.type) return xml;
  if (nodes.some(other => other.inputs.some(port => port.source?.node === node.id && port.type !== definition.type)))
    throw Error('Disconnect the current output before changing its type.');
  const context = open(xml);
  updateImageDefinition(context.node(node.id), definition);
  return finish(context);
}

export function useImageAsBaseColor(xml: string, nodes: GraphNode[], image: GraphNode, definition: Definition) {
  if (image.category !== 'image' || definition.id !== 'ND_image_color3')
    throw Error('Choose an image to use for Base Color.');
  const surface = nodes.find(node => node.required && node.category === 'standard_surface');
  const color = surface?.inputs.find(port => port.name === 'base_color');
  if (!surface || !color) throw Error('The material needs a Standard Surface.');
  const context = open(xml);
  const target = context.node(surface.id);
  const weight = findInput(target, 'base');
  if (weight && attr(weight, 'nodename') === image.id) weight.remove();
  let id = image.id;
  if (image.type !== 'color3') {
    const shared = nodes.some(node => node.inputs.some(port => port.source?.node === image.id &&
      (node.id !== surface.id || (port.name !== 'base' && port.name !== 'base_color'))));
    let element = context.node(image.id);
    if (shared) {
      element = element.cloneNode(true) as Element;
      id = uniqueName(context.nodes, image.id + '_color');
      element.setAttribute('name', id);
      setPosition(element, {x: image.at.x, y: image.at.y + 172});
      context.root.append(element);
    }
    updateImageDefinition(element, definition);
  }
  writeInput(target, color, {nodename: id});
  const roughness = surface.inputs.find(port => port.name === 'specular_roughness');
  if (roughness && !roughness.authored) writeInput(target, roughness, {value: '0.55'});
  return finish(context);
}

export function useNonMetalSurface(xml: string) {
  const context = open(xml);
  const material = [...context.nodes.values()].find(node => node.localName === 'surfacematerial');
  const connection = material && findInput(material,'surfaceshader');
  const surface = connection && context.nodes.get(attr(connection,'nodename'));
  if (!surface || surface.localName!=='standard_surface') throw Error('Expected a Standard Surface material.');
  writeInput(surface,{name:'metalness',type:'float',doc:'',value:'0'},{value:'0'});
  return finish(context);
}

export function materialChannelPreview(xml: string, channel: 'color'|'roughness') {
  const context = open(xml);
  context.root.setAttribute('stratumBlend','opaque');
  const material = [...context.nodes.values()].find(node => node.localName === 'surfacematerial');
  const connected = material && findInput(material, 'surfaceshader');
  const surface = connected && context.nodes.get(attr(connected, 'nodename'));
  if (!surface || surface.localName !== 'standard_surface') throw Error('Channel preview requires Standard Surface.');
  const port = findInput(surface, channel==='color'?'base_color':'specular_roughness');
  const values: Record<string, string> = {};
  for (const key of ['value', 'nodename', 'output']) {
    if (port?.hasAttribute(key)) values[key] = attr(port,key);
  }
  if (!Object.keys(values).length) values.value=channel==='color'?'0.8, 0.8, 0.8':'0.2';
  for (const input of authoredInputs(surface)) input.remove();
  for (const [name, value] of [['base', '0'], ['specular', '0'], ['emission', '1']])
    writeInput(surface, {name, type: 'float', doc: '', value}, {value});
  let emission=values;
  if (channel==='roughness') {
    const convert=context.doc.createElement('convert');
    const id=uniqueName(context.nodes,'roughness_preview');
    convert.setAttribute('name',id);
    convert.setAttribute('type','color3');
    convert.setAttribute('nodedef','ND_convert_float_color3');
    writeInput(convert,{name:'in',type:'float',doc:'',value:''},values);
    context.root.append(convert);
    emission={nodename:id};
  }
  writeInput(surface, {name: 'emission_color', type: 'color3', doc: '', value: ''}, emission);
  return finish(context);
}

export function moveNodes(xml: string, positions: Map<string, Point>) {
  const context = open(xml);
  for (const [id, at] of positions) setPosition(context.node(id), at);
  return finish(context);
}

export function deleteNodes(xml: string, graph: GraphNode[], selection: Set<string>) {
  const context = open(xml);
  const removed = new Set(graph.filter(node => selection.has(node.id) && !node.required).map(node => node.id));
  if (!removed.size) return xml;
  for (const id of removed) context.node(id).remove();
  for (const element of elements(context.root)) {
    for (const port of authoredInputs(element)) if (removed.has(attr(port, 'nodename'))) port.remove();
  }
  return finish(context);
}

export function copyNodes(xml: string, graph: GraphNode[], selection: Set<string>) {
  const context = open(xml);
  return graph.filter(node => selection.has(node.id) && !node.required).map(node => {
    const copy = context.node(node.id).cloneNode(true) as Element;
    setPosition(copy, node.at);
    return new XMLSerializer().serializeToString(copy);
  });
}

export function pasteNodes(xml: string, copies: string[], at: Point) {
  if (!copies.length) return {xml, ids: []};
  const context = open(xml);
  if (context.nodes.size + copies.length > capacity) throw Error('A material can contain up to 128 nodes.');
  const fragment = open(`<materialx version="1.39">${copies.join('')}</materialx>`);
  const mapping = new Map<string, string>();
  const positions = [...fragment.nodes.values()].map(node => position(node) ?? {x: 0, y: 0});
  const left = Math.min(...positions.map(p => p.x)), top = Math.min(...positions.map(p => p.y));
  const clones = [...fragment.nodes].map(([old, source], index) => {
    const node = context.doc.importNode(source, true);
    const id = uniqueName(context.nodes, old);
    if(attr(node,'uifolder')==='Parameters')
      node.setAttribute('uiname',uniqueParameterName(context.nodes.values(),attr(node,'uiname')||'Parameter'));
    context.nodes.set(id, node);
    mapping.set(old, id);
    node.setAttribute('name', id);
    setPosition(node, {x: positions[index].x - left + at.x, y: positions[index].y - top + at.y});
    return node;
  });
  for (const node of clones) {
    for (const port of authoredInputs(node).filter(port => port.hasAttribute('nodename'))) {
      const mapped = mapping.get(attr(port, 'nodename'));
      if (mapped) port.setAttribute('nodename', mapped);
      else port.remove();
    }
    context.root.append(node);
  }
  return {xml: finish(context), ids: [...mapping.values()]};
}
