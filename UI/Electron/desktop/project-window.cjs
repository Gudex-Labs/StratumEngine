'use strict';
// Electron sizes in DIP. Preserve editor bounds within the current session.
class ProjectWindowLayout {
  constructor(win){this.win=win;this.editorBounds=null;this.editorMaximized=false;}
  enterEditor(){const w=this.win;if(w.isMaximized())w.unmaximize();if(this.editorBounds)w.setBounds(this.editorBounds);else{w.setSize(1440,900);w.center();}if(this.editorMaximized)w.maximize();}
  enterManager(){const w=this.win;this.editorMaximized=w.isMaximized();this.editorBounds=w.getNormalBounds();if(this.editorMaximized)w.unmaximize();w.setSize(1280,720);w.center();}
}
module.exports={ProjectWindowLayout};
