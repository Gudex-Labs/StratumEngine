// Main-process lifecycle replies carry no native data. Keep them separate from
// actual status/configuration payloads and preserve genuine offline reporting.
export type ViewportUnavailable = {viewportUnavailable:'paused'|'offline'};
export function viewportUnavailable(value:unknown):ViewportUnavailable['viewportUnavailable']|undefined {
 const reason=(value as Partial<ViewportUnavailable>|null)?.viewportUnavailable;
 return reason==='paused'||reason==='offline'?reason:undefined;
}
