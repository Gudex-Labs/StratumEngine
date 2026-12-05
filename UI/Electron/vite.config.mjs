import {defineConfig} from 'vite';
import react from '@vitejs/plugin-react';
// Vite's inline refresh preamble is required in development only.
const csp = command => ({name:'stratum-content-security-policy',transformIndexHtml(){const dev=command==='serve';return [{tag:'meta',attrs:{'http-equiv':'Content-Security-Policy',content:`default-src 'self'; script-src 'self'${dev?" 'unsafe-inline'":''}; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'${dev?' ws://127.0.0.1:5176':''}; object-src 'none'; frame-src 'none'; base-uri 'none'`},injectTo:'head-prepend'}]}});
export default defineConfig(({command})=>({base:'./',build:{rollupOptions:{input:{main:'index.html',texture:'texture-editor.html',mx:'mx-editor.html'}}},plugins:[react(),csp(command)],server:{host:'127.0.0.1',port:5176,strictPort:true}}));
