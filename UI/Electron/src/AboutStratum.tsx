import {version} from '../package.json';
import {packages} from '../package-lock.json';
import components from '../../../third_party/components.json';

type AboutProps = {gpu?: string; version?: string; protocol?: number};

const packagesByName = Object.entries(packages).flatMap(([location, metadata]) => {
 if (!location || !('license' in metadata)) return [];
 const name = location.split('node_modules/').at(-1) || location;
 return [{location, name, version: metadata.version, license: metadata.license,
  build: 'dev' in metadata && metadata.dev === true && name !== 'electron'}];
}).sort((a, b) => a.name.localeCompare(b.name));

export function AboutStratum({gpu, version: bridge, protocol}: AboutProps) {
 return <div className="about">
  <strong>Stratum Editor {version}</strong>
  <p>Build worlds and edit materials in Stratum Engine by Gudex Labs.</p>
  <p>{gpu || 'Native graphics are offline'}{bridge && ` · Native bridge ${bridge} · Protocol ${protocol}`}</p>
  <h2>Third-party software</h2>
  <table>
   <thead><tr><th scope="col">Component</th><th scope="col">License</th></tr></thead>
   <tbody>
    {components.map(component => <tr key={component.name}>
     <th scope="row">{component.name}<small>{component.version} · {component.purpose}</small></th>
     <td>{component.license}</td>
    </tr>)}
    {packagesByName.filter(component => !component.build).map(component => <tr key={component.location}>
     <th scope="row">{component.name}<small>{component.version}</small></th><td>{component.license}</td>
    </tr>)}
   </tbody>
  </table>
  <details>
   <summary>Editor build and development dependencies</summary>
   <p>This list includes platform-specific packages recorded in the editor lockfile.</p>
   <table>
    <thead><tr><th scope="col">Package</th><th scope="col">License</th></tr></thead>
    <tbody>{packagesByName.filter(component => component.build).map(component => <tr key={component.location}>
     <th scope="row">{component.name}<small>{component.version}</small></th><td>{component.license}</td>
    </tr>)}</tbody>
   </table>
  </details>
  <p>Full notices are in THIRD_PARTY_NOTICES.md. Electron also includes LICENSES.chromium.html in its distribution.</p>
 </div>;
}
