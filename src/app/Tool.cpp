#include "Tool.h"
#include "MainWindow.h"
#include "Viewport.h"

Tool::Tool(MainWindow* mw) : QObject(mw), mw_(mw) {}
QWidget* Tool::panel() {
  if (!panel_) panel_ = createPanel();
  return panel_;
}
Document* Tool::doc() const { return mw_->doc(); }
Viewport* Tool::vp() const { return mw_->viewport(); }
void Tool::refresh() const { mw_->viewport()->update(); }
void Tool::status(const QString& s) const { mw_->setStatus(s); }
void Tool::toast(const QString& s, int kind) const { mw_->toast(s, kind); }
