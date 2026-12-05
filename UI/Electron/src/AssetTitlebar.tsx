import {ProjectGlyph, WindowControls} from './ProjectManager';
import './editor-theme.css';
import './asset-titlebar.css';

export function AssetTitlebar({editor, name, dirty, call, onError}: {
  editor: string; name: string; dirty: boolean;
  call: (action: string, args?: unknown) => Promise<unknown>;
  onError: (error: string) => void;
}) {
  return <header className="asset-titlebar">
    <ProjectGlyph size={21}/>
    <strong>{editor}</strong>
    <span className="asset-title" title={name}>{name}</span>
    {dirty && <span className="asset-unsaved">Unsaved</span>}
    <WindowControls onAction={action => call('window', action).catch(error => onError(String(error)))}/>
  </header>;
}
