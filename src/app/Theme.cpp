#include "Theme.h"
#include <QHash>
#include <QPainter>
#include <QSvgRenderer>

namespace theme {
static const QHash<QString, QString>& paths() {
  static const QHash<QString, QString> P = {
      {"addshape", R"(<path d="M12 3 4 7.5v9L12 21l8-4.5v-9Z"/><path d="M12 9v6M9 12h6"/>)"},
      {"editmesh", R"(<path d="M4 18 12 4l8 14Z"/><circle cx="12" cy="4" r="1.6" fill="currentColor"/><circle cx="4" cy="18" r="1.6" fill="currentColor"/><circle cx="20" cy="18" r="1.6" fill="currentColor"/>)"},
      {"cylinder", R"(<ellipse cx="12" cy="5.5" rx="7" ry="2.5"/><path d="M5 5.5v13c0 1.4 3.1 2.5 7 2.5s7-1.1 7-2.5v-13"/>)"},
      {"cone", R"(<path d="M12 3 5 18.5"/><path d="m12 3 7 15.5"/><ellipse cx="12" cy="18.5" rx="7" ry="2.5"/>)"},
      {"sphere", R"(<circle cx="12" cy="12" r="9"/><ellipse cx="12" cy="12" rx="9" ry="3.2"/><path d="M12 3c-2.8 2.4-2.8 15.6 0 18"/>)"},
      {"ico", R"(<path d="M12 2.5 20.5 7.5v9L12 21.5 3.5 16.5v-9Z"/><path d="M12 2.5 7.5 15h9Z"/><path d="M3.5 7.5 7.5 15 3.5 16.5M20.5 7.5 16.5 15l4 1.5M7.5 15 12 21.5 16.5 15"/>)"},
      {"torus", R"(<ellipse cx="12" cy="12" rx="9.5" ry="5.5"/><path d="M8 11.5c2.2 1.6 5.8 1.6 8 0"/><path d="M9 12.8c1.8-.9 4.2-.9 6 0"/>)"},
      {"gridplane", R"(<path d="M2 16 8 8h14l-6 8Z"/><path d="M5 12h14M12 8l-3 8M17 8l-3 8"/>)"},
      {"disc", R"(<ellipse cx="12" cy="11" rx="9" ry="4"/><path d="M3 11v2c0 2.2 4 4 9 4s9-1.8 9-4v-2"/>)"},
      {"tube", R"(<ellipse cx="12" cy="5.5" rx="7" ry="2.5"/><ellipse cx="12" cy="5.5" rx="3.5" ry="1.2"/><path d="M5 5.5v13c0 1.4 3.1 2.5 7 2.5s7-1.1 7-2.5v-13"/>)"},
      {"capsule", R"(<rect x="7" y="2.5" width="10" height="19" rx="5"/><path d="M7 12c2.8 1.3 7.2 1.3 10 0"/>)"},
      {"wedge", R"(<path d="M3 19h18L3 7Z"/><path d="m3 7 4-3v12.5M7 4l14 15"/>)"},
      {"pyramid", R"(<path d="M12 3 3 18l9 3 9-3Z"/><path d="M12 3v18"/>)"},
      {"vertex", R"(<path d="M4 18 12 6l8 12Z" opacity=".55"/><circle cx="12" cy="6" r="2.6" fill="currentColor"/>)"},
      {"edge", R"(<path d="M4 18 12 6l8 12Z" opacity=".55"/><path d="M12 6 20 18" stroke-width="3"/>)"},
      {"face", R"(<path d="M4 18 12 6l8 12Z" fill="currentColor" fill-opacity=".45"/>)"},
      {"knife", R"(<path d="M3 21 15 9l3 3L6 21Z"/><path d="m15 9 4-4a2.1 2.1 0 0 1 3 3l-4 4"/>)"},
      {"extrude", R"(<path d="M4 15h16v5H4Z"/><path d="M8 15V7h8v8"/><path d="m12 2-2 2.5M12 2l2 2.5M12 2v6"/>)"},
      {"merge", R"(<path d="M6 4v4a6 6 0 0 0 6 6 6 6 0 0 0 6-6V4"/><path d="M12 14v7"/><circle cx="12" cy="14" r="1.6" fill="currentColor"/>)"},
      {"broom", R"(<path d="m13 11 8-8"/><path d="M15 15c-1.5 2-4 4.5-7 5.5-2 .5-5 .5-5 .5s0-3 .5-5C4.5 13 7 10.5 9 9"/><path d="m9 9 6 6"/><path d="m11 7 6 6"/>)"},
      {"health", R"(<path d="M19 14c1.5-1.5 3-3.2 3-5.5A5.5 5.5 0 0 0 16.5 3c-1.8 0-3 .5-4.5 2-1.5-1.5-2.7-2-4.5-2A5.5 5.5 0 0 0 2 8.5c0 2.3 1.5 4 3 5.5l7 7Z"/><path d="M3.2 12H8l1.5-3 3 6 1.5-3h6.8"/>)"},
      {"warning", R"(<path d="m21.7 18-8-14a2 2 0 0 0-3.4 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.7-3Z"/><path d="M12 9v4M12 17h.01"/>)"},
      {"boxselect", R"(<path d="M3 7V5a2 2 0 0 1 2-2h2M17 3h2a2 2 0 0 1 2 2v2M21 17v2a2 2 0 0 1-2 2h-2M7 21H5a2 2 0 0 1-2-2v-2"/><circle cx="12" cy="12" r="2" fill="currentColor"/>)"},
      {"open", R"(<path d="m6 14 1.5-2.9A2 2 0 0 1 9.24 10H20a2 2 0 0 1 1.94 2.5l-1.54 6a2 2 0 0 1-1.95 1.5H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h3.9a2 2 0 0 1 1.69.9l.81 1.2a2 2 0 0 0 1.67.9H18a2 2 0 0 1 2 2v2"/>)"},
      {"lock", R"(<rect width="18" height="11" x="3" y="11" rx="2" ry="2"/><path d="M7 11V7a5 5 0 0 1 10 0v4"/>)"},
      {"unlock", R"(<rect width="18" height="11" x="3" y="11" rx="2" ry="2"/><path d="M7 11V7a5 5 0 0 1 9.9-1"/>)"},
      {"folder", R"(<path d="M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.9a2 2 0 0 1-1.69-.9L9.6 3.9A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2Z"/>)"},
      {"folderplus", R"(<path d="M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.9a2 2 0 0 1-1.69-.9L9.6 3.9A2 2 0 0 0 7.93 3H4a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2Z"/><line x1="12" x2="12" y1="10" y2="16"/><line x1="9" x2="15" y1="13" y2="13"/>)"},
      {"save", R"(<path d="M15.2 3a2 2 0 0 1 1.4.6l3.8 3.8a2 2 0 0 1 .6 1.4V19a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path d="M17 21v-7a1 1 0 0 0-1-1H8a1 1 0 0 0-1 1v7"/><path d="M7 3v4a1 1 0 0 0 1 1h7"/>)"},
      {"file", R"(<path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7Z"/><path d="M14 2v4a2 2 0 0 0 2 2h4"/>)"},
      {"fileplus", R"(<path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7Z"/><path d="M14 2v4a2 2 0 0 0 2 2h4"/><path d="M9 15h6"/><path d="M12 18v-6"/>)"},
      {"files", R"(<path d="M20 7h-3a2 2 0 0 1-2-2V2"/><path d="M9 18a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h7l4 4v10a2 2 0 0 1-2 2Z"/><path d="M3 7.6v12.8A1.6 1.6 0 0 0 4.6 22h9.8"/>)"},
      {"up", R"(<path d="m18 15-6-6-6 6"/>)"},
      {"down", R"(<path d="m6 9 6 6 6-6"/>)"},
      {"clock", R"(<circle cx="12" cy="12" r="10"/><polyline points="12 6 12 12 16 14"/>)"},
      {"import", R"(<path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="17 8 12 3 7 8"/><line x1="12" x2="12" y1="3" y2="15"/>)"},
      {"export", R"(<path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" x2="12" y1="15" y2="3"/>)"},
      {"undo", R"(<path d="M9 14 4 9l5-5"/><path d="M4 9h10.5a5.5 5.5 0 0 1 5.5 5.5a5.5 5.5 0 0 1-5.5 5.5H11"/>)"},
      {"redo", R"(<path d="m15 14 5-5-5-5"/><path d="M20 9H9.5A5.5 5.5 0 0 0 4 14.5A5.5 5.5 0 0 0 9.5 20H13"/>)"},
      {"select", R"(<path d="M4.04 4.69a.5.5 0 0 1 .65-.65l16 6.5a.5.5 0 0 1-.06.95l-6.12 1.58a2 2 0 0 0-1.44 1.44l-1.58 6.12a.5.5 0 0 1-.95.06z"/>)"},
      {"move", R"(<polyline points="5 9 2 12 5 15"/><polyline points="9 5 12 2 15 5"/><polyline points="15 19 12 22 9 19"/><polyline points="19 9 22 12 19 15"/><line x1="2" x2="22" y1="12" y2="12"/><line x1="12" x2="12" y1="2" y2="22"/>)"},
      {"plane", R"(<path d="M2.5 16.5 8 11h13.5L16 16.5z"/><path d="M12 2v6.5"/><path d="M12 19v3"/><path d="m9.5 5 2.5-3 2.5 3"/>)"},
      {"circle", R"(<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="4" stroke-dasharray="2.2 2.2"/><path d="M12 3v2M12 19v2M3 12h2M19 12h2"/>)"},
      {"contour", R"(<path d="M5 17C2 14 3 6 9 4.5s12 1 12 6.5-6 8-11 6.5"/><circle cx="5" cy="17" r="2"/><circle cx="9" cy="4.5" r="1.4"/><circle cx="21" cy="11" r="1.4"/><path d="M5 19v3"/>)"},
      {"lasso", R"(<path d="M7 22a5 5 0 0 1-2-4"/><path d="M3.3 14A6.8 6.8 0 0 1 2 10c0-4.4 4.5-8 10-8s10 3.6 10 8-4.5 8-10 8a12 12 0 0 1-5-1"/><path d="M5 18a2 2 0 1 0 0-4 2 2 0 0 0 0 4z"/>)"},
      {"brush", R"(<path d="m14.6 17.9-10.7-2.9"/><path d="M18.4 2.6a1 1 0 1 1 3 3l-4 4a.5.5 0 0 0 0 .7l.9.9a2.4 2.4 0 0 1 0 3.4l-.9.9a.5.5 0 0 1-.7 0L8.4 7.3a.5.5 0 0 1 0-.7l.9-.9a2.4 2.4 0 0 1 3.4 0l.9.9a.5.5 0 0 0 .7 0z"/><path d="M9 8c-1.8 2.7-4 3.5-6.6 3.9a.5.5 0 0 0-.3.8l7.3 8.9a1 1 0 0 0 1.2.2C12.7 20.4 16 16.8 16 15"/>)"},
      {"connector", R"(<path d="M12 22v-5"/><path d="M9 8V2"/><path d="M15 8V2"/><path d="M18 8v5a4 4 0 0 1-4 4h-4a4 4 0 0 1-4-4V8Z"/>)"},
      {"boolean", R"(<rect x="3" y="3" width="12" height="12" rx="2"/><rect x="9" y="9" width="12" height="12" rx="2"/>)"},
      {"sculpt", R"(<path d="m21.6 3.6-1.3-1.3a1.2 1.2 0 0 0-1.7 0L2.4 18.6a1.2 1.2 0 0 0 0 1.7l1.3 1.3a1.2 1.2 0 0 0 1.7 0L21.6 5.4a1.2 1.2 0 0 0 0-1.8"/><path d="m14 7 3 3"/><path d="M5 6v4"/><path d="M19 14v4"/><path d="M10 2v2"/><path d="M7 8H3"/><path d="M21 16h-4"/><path d="M11 3H9"/>)"},
      {"subdivide", R"(<rect x="3" y="3" width="18" height="18" rx="2"/><path d="M3 12h18"/><path d="M12 3v18"/><path d="M3 3l18 18"/>)"},
      {"check", R"(<path d="M20 13c0 5-3.5 7.5-7.7 9a1 1 0 0 1-.7 0C7.5 20.5 4 18 4 13V6a1 1 0 0 1 1-1c2 0 4.5-1.2 6.2-2.7a1.2 1.2 0 0 1 1.5 0C14.5 3.8 17 5 19 5a1 1 0 0 1 1 1z"/><path d="m9 12 2 2 4-4"/>)"},
      {"repair", R"(<path d="M14.7 6.3a1 1 0 0 0 0 1.4l1.6 1.6a1 1 0 0 0 1.4 0l3.8-3.8a6 6 0 0 1-7.9 7.9l-6.9 6.9a2.1 2.1 0 0 1-3-3l6.9-6.9a6 6 0 0 1 7.9-7.9l-3.8 3.8z"/>)"},
      {"measure", R"(<path d="M21.3 15.3a2.4 2.4 0 0 1 0 3.4l-2.6 2.6a2.4 2.4 0 0 1-3.4 0L2.7 8.7a2.4 2.4 0 0 1 0-3.4l2.6-2.6a2.4 2.4 0 0 1 3.4 0Z"/><path d="m14.5 12.5 2-2"/><path d="m11.5 9.5 2-2"/><path d="m8.5 6.5 2-2"/><path d="m17.5 15.5 2-2"/>)"},
      {"eye", R"(<path d="M2.06 12.35a1 1 0 0 1 0-.7 10.75 10.75 0 0 1 19.88 0 1 1 0 0 1 0 .7 10.75 10.75 0 0 1-19.88 0"/><circle cx="12" cy="12" r="3"/>)"},
      {"eyeoff", R"(<path d="M10.73 5.08a10.74 10.74 0 0 1 11.2 6.57 1 1 0 0 1 0 .7 10.75 10.75 0 0 1-1.44 2.49"/><path d="M14.08 14.16a3 3 0 0 1-4.24-4.24"/><path d="M17.48 17.5a10.75 10.75 0 0 1-15.42-5.15 1 1 0 0 1 0-.7 10.75 10.75 0 0 1 4.45-5.14"/><path d="m2 2 20 20"/>)"},
      {"trash", R"(<path d="M3 6h18"/><path d="M19 6v14c0 1-1 2-2 2H7c-1 0-2-1-2-2V6"/><path d="M8 6V4c0-1 1-2 2-2h4c1 0 2 1 2 2v2"/>)"},
      {"copy", R"(<rect width="14" height="14" x="8" y="8" rx="2" ry="2"/><path d="M4 16c-1.1 0-2-.9-2-2V4c0-1.1.9-2 2-2h10c1.1 0 2 .9 2 2"/>)"},
      {"help", R"(<circle cx="12" cy="12" r="10"/><path d="M9.09 9a3 3 0 0 1 5.83 1c0 2-3 3-3 3"/><path d="M12 17h.01"/>)"},
      {"sample", R"(<circle cx="12" cy="4.5" r="2.5"/><path d="m9 21 3-7 3 7"/><path d="m5 9 7 2 7-2"/><path d="M12 11v3"/>)"},
      {"frame", R"(<circle cx="12" cy="12" r="3"/><path d="M3 7V5a2 2 0 0 1 2-2h2"/><path d="M17 3h2a2 2 0 0 1 2 2v2"/><path d="M21 17v2a2 2 0 0 1-2 2h-2"/><path d="M7 21H5a2 2 0 0 1-2-2v-2"/>)"},
      {"magnet", R"(<path d="m6 15-4-4 6.75-6.77a7.79 7.79 0 0 1 11 11L13 22l-4-4 6.39-6.36a2.14 2.14 0 0 0-3-3L6 15"/><path d="m5 8 4 4"/><path d="m12 15 4 4"/>)"},
      {"mirror", R"(<path d="M8 3H5a2 2 0 0 0-2 2v14c0 1.1.9 2 2 2h3"/><path d="M16 3h3a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2h-3"/><path d="M12 20v2"/><path d="M12 14v2"/><path d="M12 8v2"/><path d="M12 2v2"/>)"},
      {"cube", R"(<path d="M21 8a2 2 0 0 0-1-1.73l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.73l7 4a2 2 0 0 0 2 0l7-4A2 2 0 0 0 21 16Z"/><path d="m3.3 7 8.7 5 8.7-5"/><path d="M12 22V12"/>)"},
      {"rotate", R"(<path d="M21 12a9 9 0 1 1-9-9c2.52 0 4.93 1 6.74 2.74L21 8"/><path d="M21 3v5h-5"/>)"},
      {"scale", R"(<polyline points="15 3 21 3 21 9"/><polyline points="9 21 3 21 3 15"/><line x1="21" x2="14" y1="3" y2="10"/><line x1="3" x2="10" y1="21" y2="14"/>)"},
      {"ok", R"(<path d="M20 6 9 17l-5-5"/>)"},
      {"x", R"(<path d="M18 6 6 18"/><path d="m6 6 12 12"/>)"},
      {"layers", R"(<path d="M12.83 2.18a2 2 0 0 0-1.66 0L2.6 6.08a1 1 0 0 0 0 1.83l8.58 3.91a2 2 0 0 0 1.66 0l8.58-3.9a1 1 0 0 0 0-1.83Z"/><path d="m22 17.65-9.17 4.16a2 2 0 0 1-1.66 0L2 17.65"/><path d="m22 12.65-9.17 4.16a2 2 0 0 1-1.66 0L2 12.65"/>)"},
      {"scissors", R"(<circle cx="6" cy="6" r="3"/><path d="M8.12 8.12 12 12"/><path d="M20 4 8.12 15.88"/><circle cx="6" cy="18" r="3"/><path d="M14.8 14.8 20 20"/>)"},
      {"floor", R"(<path d="M12 15V3"/><path d="m6 9 6 6 6-6"/><path d="M19 21H5"/>)"},
      {"sparkles", R"(<path d="M9.94 15.5A2 2 0 0 0 8.5 14.06l-6.14-1.58a.5.5 0 0 1 0-.96L8.5 9.94A2 2 0 0 0 9.94 8.5l1.58-6.14a.5.5 0 0 1 .96 0l1.58 6.14a2 2 0 0 0 1.44 1.44l6.14 1.58a.5.5 0 0 1 0 .96l-6.14 1.58a2 2 0 0 0-1.44 1.44l-1.58 6.14a.5.5 0 0 1-.96 0z"/>)"},
      {"union", R"(<path d="M4 4h10v6h6v10H10v-6H4z"/>)"},
      {"subtract", R"(<path d="M4 4h10v6h-4v4H4z"/><rect x="10" y="10" width="10" height="10" rx="1" stroke-dasharray="2 2"/>)"},
      {"intersect", R"(<rect x="3" y="3" width="12" height="12" rx="1" stroke-dasharray="2 2"/><rect x="9" y="9" width="12" height="12" rx="1" stroke-dasharray="2 2"/><rect x="9" y="9" width="6" height="6" fill="currentColor"/>)"},
      {"split", R"(<path d="M16 3h5v5"/><path d="M8 3H3v5"/><path d="M12 22v-8.3a4 4 0 0 0-1.17-2.83L3 3"/><path d="m15 9 6-6"/>)"},
      {"plus", R"(<path d="M5 12h14"/><path d="M12 5v14"/>)"},
      {"minus", R"(<path d="M5 12h14"/>)"},
      {"settings", R"(<path d="M12.22 2h-.44a2 2 0 0 0-2 2v.18a2 2 0 0 1-1 1.73l-.43.25a2 2 0 0 1-2 0l-.15-.08a2 2 0 0 0-2.73.73l-.22.38a2 2 0 0 0 .73 2.73l.15.1a2 2 0 0 1 1 1.72v.51a2 2 0 0 1-1 1.74l-.15.09a2 2 0 0 0-.73 2.73l.22.38a2 2 0 0 0 2.73.73l.15-.08a2 2 0 0 1 2 0l.43.25a2 2 0 0 1 1 1.73V20a2 2 0 0 0 2 2h.44a2 2 0 0 0 2-2v-.18a2 2 0 0 1 1-1.73l.43-.25a2 2 0 0 1 2 0l.15.08a2 2 0 0 0 2.73-.73l.22-.39a2 2 0 0 0-.73-2.73l-.15-.08a2 2 0 0 1-1-1.74v-.5a2 2 0 0 1 1-1.74l.15-.09a2 2 0 0 0 .73-2.73l-.22-.38a2 2 0 0 0-2.73-.73l-.15.08a2 2 0 0 1-2 0l-.43-.25a2 2 0 0 1-1-1.73V4a2 2 0 0 0-2-2z"/><circle cx="12" cy="12" r="3"/>)"},
      {"mouse", R"(<rect x="5" y="2" width="14" height="20" rx="7"/><path d="M12 6v4"/>)"},
      {"logo", R"(<path d="M12 2 3 7v10l9 5 9-5V7z"/><path d="M3 7l9 5 9-5"/><path d="M12 12v10"/><path d="M2 14.5 22 9.5" stroke-width="2.2"/>)"},
      {"wire", R"(<path d="M12 2 3 7v10l9 5 9-5V7z"/><path d="M3 7l9 5 9-5M12 12v10M3 17l9-5M21 17l-9-5"/>)"},
      {"solid", R"(<path d="M12 2 3 7v10l9 5 9-5V7z" fill="currentColor" fill-opacity="0.35"/><path d="M3 7l9 5 9-5M12 12v10"/>)"},
      {"xray", R"(<path d="M12 2 3 7v10l9 5 9-5V7z" stroke-dasharray="2 2"/><path d="M3 7l9 5 9-5M12 12v10" stroke-opacity="0.5"/>)"},
      {"chevleft", R"(<path d="m14.5 6-6 6 6 6"/><path d="M19 5v14"/>)"},
      {"chevright", R"(<path d="m9.5 6 6 6-6 6"/><path d="M5 5v14"/>)"},
      {"refresh", R"(<path d="M20 11a8 8 0 1 0-2.34 5.66"/><path d="M20 4v7h-7"/>)"},
      {"sliders", R"(<path d="M4 7h10M18 7h2M4 17h4M12 17h8"/><circle cx="16" cy="7" r="2"/><circle cx="10" cy="17" r="2"/>)"},
      {"stop", R"(<rect x="6.5" y="6.5" width="11" height="11" rx="2"/>)"},
      {"heart", R"(<path d="M19 14c1.49-1.46 3-3.21 3-5.5A5.5 5.5 0 0 0 16.5 3c-1.76 0-3 .5-4.5 2-1.5-1.5-2.74-2-4.5-2A5.5 5.5 0 0 0 2 8.5c0 2.3 1.5 4.05 3 5.5l7 7Z"/>)"},
      {"search", R"(<circle cx="11" cy="11" r="8"/><path d="m21 21-4.3-4.3"/>)"},
      {"globe", R"(<circle cx="12" cy="12" r="10"/><path d="M12 2a14.5 14.5 0 0 0 0 20 14.5 14.5 0 0 0 0-20"/><path d="M2 12h20"/>)"},
      {"gift", R"(<rect x="3" y="8" width="18" height="4" rx="1"/><path d="M12 8v13"/><path d="M19 12v7a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2v-7"/><path d="M7.5 8a2.5 2.5 0 0 1 0-5A4.8 8 0 0 1 12 8a4.8 8 0 0 1 4.5-5 2.5 2.5 0 0 1 0 5"/>)"},
      {"github", R"(<path d="M15 22v-4a4.8 4.8 0 0 0-1-3.5c3 0 6-2 6-5.5.08-1.25-.27-2.48-1-3.5.28-1.15.28-2.35 0-3.5 0 0-1 0-3 1.5-2.64-.5-5.36-.5-8 0C6 2 5 2 5 2c-.3 1.15-.3 2.35 0 3.5A5.403 5.403 0 0 0 4 9c0 3.5 3 5.5 6 5.5-.39.49-.68 1.05-.85 1.65-.17.6-.22 1.23-.15 1.85v4"/><path d="M9 18c-4.51 2-5-2-7-2"/>)"},
      {"sparkles", R"(<path d="M9.94 15.5A2 2 0 0 0 8.5 14.06l-6.14-1.58a.5.5 0 0 1 0-.96L8.5 9.94A2 2 0 0 0 9.94 8.5l1.58-6.14a.5.5 0 0 1 .96 0L14.06 8.5A2 2 0 0 0 15.5 9.94l6.14 1.58a.5.5 0 0 1 0 .96L15.5 14.06a2 2 0 0 0-1.44 1.44l-1.58 6.14a.5.5 0 0 1-.96 0z"/>)"},
      {"target", R"(<circle cx="12" cy="12" r="10"/><circle cx="12" cy="12" r="6"/><circle cx="12" cy="12" r="2"/>)"},
      {"point", R"(<circle cx="12" cy="12" r="4"/><circle cx="12" cy="12" r="9" stroke-opacity="0.4"/>)"},
  };
  return P;
}

QPixmap pixmap(const QString& name, const QColor& c, int px, qreal dpr) {
  QString body = paths().value(name, paths().value("help"));
  body.replace("currentColor", c.name());
  QString svg = QString("<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24' fill='none' "
                        "stroke='%1' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>%2</svg>")
                    .arg(c.name(), body);
  QSvgRenderer r(svg.toUtf8());
  QPixmap pm(int(px * dpr), int(px * dpr));
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  r.render(&p);
  p.end();
  pm.setDevicePixelRatio(dpr);
  return pm;
}

QIcon icon(const QString& name, const QColor& c, int px) {
  static QHash<QString, QIcon> cache;
  QString key = name + c.name() + QString::number(px);
  auto it = cache.find(key);
  if (it != cache.end()) return *it;
  QIcon ic;
  ic.addPixmap(pixmap(name, c, px), QIcon::Normal, QIcon::Off);
  ic.addPixmap(pixmap(name, QColor("#ffffff"), px), QIcon::Normal, QIcon::On);
  ic.addPixmap(pixmap(name, QColor("#ffffff"), px), QIcon::Active, QIcon::Off);
  ic.addPixmap(pixmap(name, QColor("#ffffff"), px), QIcon::Active, QIcon::On);
  ic.addPixmap(pixmap(name, QColor("#4a5160"), px), QIcon::Disabled, QIcon::Off);
  cache.insert(key, ic);
  return ic;
}

QColor partColor(int i) {
  static const char* C[] = {"#c9ced8", "#6fa8ff", "#ffb86b", "#7ee0a6", "#ff8fa3", "#b69cff", "#5fd4e6", "#f2d76b", "#ff9b70", "#9fd36b"};
  return QColor(C[((i % 10) + 10) % 10]);
}

QString styleSheet(bool neon) {
  QString base = QString(R"(
* { font-family: "Segoe UI", "Inter", "Noto Sans", "DejaVu Sans", sans-serif; font-size: 13px; color: %1; outline: 0; }
QMainWindow, QWidget#root { background: %2; }
QToolTip { background: #0d0f13; color: %1; border: 1px solid %4; border-radius: 6px; padding: 6px 8px; }
QWidget#topbar { background: %3; border-bottom: 1px solid %4; }
QWidget#leftbar { background: %3; border-right: 1px solid %4; }
QWidget#rightbar { background: %3; border-left: 1px solid %4; }
QWidget#statusbar { background: %3; border-top: 1px solid %4; }
QLabel#title { font-size: 15px; font-weight: 600; }
QLabel#muted, QLabel[muted="true"] { color: %5; }
QLabel#section { color: %5; font-size: 11px; font-weight: 600; letter-spacing: 1px; padding: 8px 2px 2px 2px; }
QLabel#cardTitle { font-size: 13px; font-weight: 600; }
QLabel#hintKey { background: #2a2f3a; border: 1px solid #3a4150; border-radius: 4px; padding: 0 5px; color: %1; font-size: 11px; }
QFrame#card { background: %6; border: 1px solid %4; border-radius: 10px; }
QFrame#hintCard { background: rgba(20,22,28,225); border: 1px solid #343b49; border-radius: 12px; }
QFrame#sep { background: %4; max-height: 1px; min-height: 1px; }

QToolButton { background: transparent; border: 1px solid transparent; border-radius: 8px; padding: 5px; }
QToolButton:hover { background: #262b35; border-color: #303644; }
QToolButton:pressed { background: #1e2330; }
QToolButton:checked { background: rgba(74,125,255,0.18); border-color: rgba(74,125,255,0.55); }
QToolButton:disabled { color: #4a5160; }
QToolButton#tool { text-align: left; padding: 7px 9px; font-size: 12.5px; }
QToolButton#collapseBtn { border: 1px solid transparent; border-radius: 6px; padding: 2px; background: transparent; }
QToolButton#collapseBtn:hover { background: rgba(124,92,255,0.18); border-color: rgba(124,92,255,0.5); }
QToolButton#tool:checked { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 rgba(74,125,255,0.30), stop:1 rgba(176,77,255,0.14)); border-color: rgba(74,125,255,0.6); }
QToolButton#seg { border-radius: 0; border: 1px solid %4; padding: 5px 4px; background: %6; }
QToolButton#seg:checked { background: rgba(74,125,255,0.25); border-color: rgba(74,125,255,0.7); }
QToolButton#segL { border-top-left-radius: 8px; border-bottom-left-radius: 8px; }
QToolButton#segR { border-top-right-radius: 8px; border-bottom-right-radius: 8px; }

QPushButton { background: %6; border: 1px solid %4; border-radius: 8px; padding: 7px 14px; }
QPushButton:hover { background: #2a303b; border-color: #3a4252; }
QPushButton:pressed { background: #1d2129; }
QPushButton:disabled { color: #59606e; background: #1b1e24; }
QPushButton#primary { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #4a7dff, stop:1 #7d63ff); border: 1px solid #6a8fff; color: white; font-weight: 600; }
QPushButton#primary:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #6390ff, stop:1 #8d76ff); }
QPushButton#primary:disabled { background: #2a3350; border-color: #33406a; color: #8892b0; }
QPushButton#danger { color: #ff8c97; }
QPushButton#chip { padding: 4px 10px; border-radius: 12px; font-size: 12px; }
QPushButton#chip:checked { background: rgba(74,125,255,0.25); border-color: rgba(74,125,255,0.7); }

QLineEdit, QDoubleSpinBox, QSpinBox, QComboBox { background: #14171c; border: 1px solid %4; border-radius: 7px; padding: 4px 8px; min-height: 22px; selection-background-color: %7; }
QLineEdit:focus, QDoubleSpinBox:focus, QSpinBox:focus, QComboBox:focus { border-color: %7; }
QDoubleSpinBox::up-button, QDoubleSpinBox::down-button, QSpinBox::up-button, QSpinBox::down-button { width: 0; border: none; }
QComboBox::drop-down { border: none; width: 18px; }
QComboBox::down-arrow { image: none; border-left: 4px solid transparent; border-right: 4px solid transparent; border-top: 5px solid %5; margin-right: 6px; }
QComboBox QAbstractItemView { background: #1b1f26; border: 1px solid %4; border-radius: 8px; selection-background-color: rgba(74,125,255,0.3); padding: 4px; }

QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 30px; height: 16px; border-radius: 8px; background: #2b303a; border: 1px solid #3a4150; }
QCheckBox::indicator:checked { background: %7; border-color: %7; }

QSlider::groove:horizontal { height: 4px; background: #2b303a; border-radius: 2px; }
QSlider::sub-page:horizontal { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #4a7dff, stop:1 #9a5cff); border-radius: 2px; }
QSlider::handle:horizontal { background: #e6e8ee; width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; }
QSlider::handle:horizontal:hover { background: white; }

QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }
QScrollBar:vertical { background: transparent; width: 8px; margin: 2px; }
QScrollBar::handle:vertical { background: #343a46; border-radius: 3px; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: #454d5c; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
QScrollBar:horizontal { height: 0; }

QListWidget, QTreeWidget { background: transparent; border: none; }
QTreeWidget::item { border-radius: 8px; padding: 1px; margin: 1px 0; }
QTreeWidget::item:hover { background: #232832; }
QTreeWidget::item:selected { background: rgba(74,125,255,0.20); }
QTreeWidget { show-decoration-selected: 0; }
QTreeWidget::branch, QTreeWidget::branch:selected, QTreeWidget::branch:hover { background: transparent; }
QListWidget::item { border-radius: 8px; padding: 2px; margin: 1px 0; }
QListWidget::item:hover { background: #232832; }
QListWidget::item:selected { background: rgba(74,125,255,0.20); }

QProgressBar { background: #232830; border: none; border-radius: 3px; max-height: 6px; min-height: 6px; text-align: center; }
QProgressBar::chunk { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #4a7dff, stop:1 #9a5cff); border-radius: 3px; }
QMenu { background: #1b1f26; border: 1px solid %4; border-radius: 10px; padding: 6px; }
QMenu::item { padding: 6px 22px 6px 12px; border-radius: 6px; }
QMenu::item:selected { background: rgba(74,125,255,0.25); }
QMenu::separator { height: 1px; background: %4; margin: 4px 6px; }
QDialog { background: %3; }
QTabWidget::pane { border: none; }
QTabBar::tab { background: transparent; padding: 6px 12px; color: %5; border-bottom: 2px solid transparent; }
QTabBar::tab:selected { color: %1; border-bottom-color: %7; }
QTextBrowser { background: transparent; border: none; }
)")
      .arg(text.name(), bg.name(), panel.name(), border.name(), text2.name(), panel2.name(), accent.name());
  if (!neon) return base;
  // camada neon: gradientes azul elétrico → violeta (#2a6bff → #b04dff)
  return base + R"(
QToolButton:checked { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 rgba(42,107,255,0.30), stop:1 rgba(176,77,255,0.24));
  border: 1px solid qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #4f86ff, stop:1 #b867ff); }
QToolButton:hover { border-color: rgba(150,110,255,0.45); }
QToolButton#tool:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 rgba(42,107,255,0.10), stop:1 rgba(176,77,255,0.06)); }
QToolButton#tool:checked, QToolButton#tool:checked:hover { background: transparent; border: 1px solid transparent; color: white; }
QToolButton#seg:checked { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 rgba(42,107,255,0.40), stop:1 rgba(176,77,255,0.34)); border-color: #8f74ff; color: white; }
QPushButton:hover { border-color: rgba(150,110,255,0.55); }
QPushButton#primary { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #2a6bff, stop:1 #b04dff); border: 1px solid #8a7dff; }
QPushButton#primary:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #4a82ff, stop:1 #c26cff); border-color: #d2a6ff; }
QPushButton#chip:checked { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 rgba(42,107,255,0.40), stop:1 rgba(176,77,255,0.34)); border-color: #8f74ff; }
QLineEdit:focus, QDoubleSpinBox:focus, QSpinBox:focus, QComboBox:focus { border: 1px solid qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #4f86ff, stop:1 #b867ff); }
QCheckBox::indicator:checked { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #2a6bff, stop:1 #b04dff); border-color: #8a7dff; }
QSlider::sub-page:horizontal { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #2a6bff, stop:1 #b04dff); }
QSlider::handle:horizontal:hover { background: white; border: 2px solid #b26bff; }
QScrollBar::handle:vertical:hover { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #3d6fe0, stop:1 #8d55d8); }
QListWidget::item:selected, QTreeWidget::item:selected { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 rgba(42,107,255,0.30), stop:1 rgba(176,77,255,0.18)); }
QMenu::item:selected { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 rgba(42,107,255,0.35), stop:1 rgba(176,77,255,0.25)); }
QTabBar::tab:selected { border-bottom-color: #b04dff; }
QFrame#card:hover { border-color: rgba(140,110,255,0.35); }
)";
}

QIcon appIcon() {
  static QIcon ic;
  if (ic.isNull())
    for (int n : {16, 20, 24, 32, 40, 48, 64, 96, 128, 256, 512}) ic.addFile(QString(":/icon/fractomi-%1.png").arg(n), QSize(n, n));
  return ic;
}
}  // namespace theme
