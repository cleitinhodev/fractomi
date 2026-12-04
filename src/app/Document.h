#pragma once
#include <QColor>
#include <QObject>
#include <QString>
#include <memory>
#include "core/Bvh.h"
#include "core/Mesh.h"
#include "core/MeshOps.h"
#include "core/Connectors.h"
#include <QElapsedTimer>

namespace r3d::project { struct Data; }

/// Uma peça da cena (malha imutável compartilhada, cor, visibilidade)
struct Part {
  int id = 0;
  QString name;
  r3d::MeshPtr mesh;
  QColor color;
  bool visible = true;      // efetiva: própria E de todas as pastas acima
  bool locked = false;      // efetivo: própria OU de alguma pasta acima
  bool ownVisible = true, ownLocked = false;
  int folder = 0;           // pasta (0 = raiz)
  int order = 0;            // posição entre os irmãos (pastas e peças)
  // caches (recriados quando a malha muda)
  std::shared_ptr<const r3d::Bvh> bvh;
  std::shared_ptr<const r3d::Report> report;
  uint64_t version = 0;  // muda a cada nova malha (GPU)
};

/// Pasta (grupo) do painel de camadas
struct Folder {
  int id = 0;
  QString name;
  int parent = 0;
  int order = 0;
  bool ownVisible = true, ownLocked = false, collapsed = false;
  bool visible = true, locked = false;  // efetivos
};
/// Item da árvore de camadas (pasta ou peça) — usado para reordenar
struct LayerRef {
  bool folder = false;
  int id = 0;
  bool operator==(const LayerRef& o) const { return folder == o.folder && id == o.id; }
};
struct LayerEntry {
  LayerRef ref;
  int parent = 0;  // pasta-mãe (0 = raiz); a ordem da lista define a ordem entre irmãos
};

struct PickHit {
  int part = -1;  // índice
  r3d::Hit hit;
  bool ok() const { return part >= 0; }
};

inline void docSetCaches(std::vector<Part>& parts, int id, uint64_t ver, std::shared_ptr<const r3d::Bvh> b,
                         std::shared_ptr<const r3d::Report> r) {
  for (auto& p : parts)
    if (p.id == id && p.version == ver) { p.bvh = std::move(b); p.report = std::move(r); }
}

/// Documento: lista de peças, seleção e histórico (desfazer/refazer por instantâneos)
class Document : public QObject {
  Q_OBJECT
 public:
  explicit Document(QObject* parent = nullptr);
  const std::vector<Part>& parts() const { return parts_; }
  int count() const { return (int)parts_.size(); }
  const Part* part(int i) const { return i >= 0 && i < count() ? &parts_[i] : nullptr; }
  int indexOf(int id) const;
  int active() const { return active_; }
  const std::vector<int>& selection() const { return sel_; }
  bool isSelected(int i) const;
  const Part* activePart() const { return part(active_); }
  r3d::AABB bounds(bool selectedOnly = false) const;
  size_t totalTris() const;

  // ---- edição (cada uma cria um passo de desfazer quando undoLabel não é vazio)
  void begin(const QString& label);  // instantâneo antes de alterar
  /// como begin, mas junta edições seguidas com o mesmo rótulo (campos numéricos)
  void beginMerge(const QString& label, int windowMs = 1500);
  int addPart(r3d::Mesh m, const QString& name, int colorIndex = -1);
  void setMesh(int i, r3d::Mesh m);
  void setMeshPtr(int i, r3d::MeshPtr m);
  void removePart(int i);
  void setName(int i, const QString& n);
  void setVisible(int i, bool v);
  void setColor(int i, const QColor& c);
  void setLocked(int i, bool l);
  void clear();
  void clearHistory();
  /// adiciona logo depois da peça `afterId` (mesma pasta); -1 se não existir → fim da raiz
  int addPartAfter(r3d::Mesh m, const QString& name, int afterId, int colorIndex = -1);

  // ---- árvore de camadas (pastas)
  const std::vector<Folder>& folders() const { return folders_; }
  const Folder* folder(int id) const;
  int createFolder(const QString& name, int parent = 0, int afterRefOrder = -1);
  void renameFolder(int id, const QString& name);
  void setFolderVisible(int id, bool v);
  void setFolderLocked(int id, bool l);
  void setFolderCollapsed(int id, bool c);
  /// remove a pasta; withContents=false devolve o conteúdo para a pasta-mãe
  void deleteFolder(int id, bool withContents);
  /// filhos (pastas e peças) de uma pasta, na ordem de exibição
  std::vector<LayerRef> children(int folderId) const;
  /// pastas da raiz até a pasta (nomes), para subpastas na exportação
  QStringList folderPath(int folderId) const;
  /// true se `folderId` é `ancestor` ou está dentro dele
  bool folderWithin(int folderId, int ancestor) const;
  /// aplica uma nova árvore (lista em pré-ordem); itens ausentes mantêm o lugar
  void setLayout(const std::vector<LayerEntry>& entries);
  /// move itens para dentro de uma pasta (no fim) — menu de contexto
  void moveInto(const std::vector<LayerRef>& items, int folderId);
  /// sobe (-1) ou desce (+1) um item entre os irmãos
  void moveStep(const LayerRef& item, int delta);
  std::vector<LayerEntry> layout() const;
  int lockedCount() const;

  // ---- projeto
  void toProject(r3d::project::Data& d) const;
  void fromProject(const r3d::project::Data& d);

  void select(int i, bool additive = false);
  void selectOnly(const std::vector<int>& list);
  void clearSelection();

  // encaixes em edição (objetos de prévia; entram no desfazer/refazer)
  const std::vector<r3d::ConnObj>& connectors() const { return conns_; }
  void setConnectors(std::vector<r3d::ConnObj> c) { conns_ = std::move(c); dirty(); emit connectorsChanged(); }

  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  QString undoLabel() const { return undo_.empty() ? QString() : undo_.back().label; }
  QString redoLabel() const { return redo_.empty() ? QString() : redo_.back().label; }
  void undo();
  void redo();

  PickHit pick(const r3d::vec3& o, const r3d::vec3& d, bool visibleOnly = true) const;
  void ensureCaches(int i);  // BVH + relatório (síncrono)
  /// instala caches calculados em segundo plano (ignora se a malha mudou)
  void setCaches(int id, uint64_t ver, std::shared_ptr<const r3d::Bvh> b, std::shared_ptr<const r3d::Report> r) {
    docSetCaches(parts_, id, ver, std::move(b), std::move(r));
    emit cachesReady();
  }
  bool modified() const { return modified_; }
  void setModified(bool m);

 signals:
  void changed();           // peças / malhas
  void selectionChanged();
  void historyChanged();
  void cachesReady();
  void connectorsChanged();
  void modifiedChanged(bool);

 private:
  struct Snap { QString label; std::vector<Part> parts; std::vector<int> sel; int active; std::vector<r3d::ConnObj> conns; std::vector<Folder> folders; };
  std::vector<Folder> folders_;
  int nextFolderId_ = 1;
  Folder* folderMut(int id);
  /// renumera a ordem dos irmãos, reordena parts_ em pré-ordem e recalcula visibilidade/bloqueio
  void normalize();
  void recomputeEffective();
  void dirty();
  std::vector<r3d::ConnObj> conns_;
  QElapsedTimer mergeClock_;
  void restore(Snap& s);
  std::vector<Part> parts_;
  std::vector<int> sel_;
  int active_ = -1;
  int nextId_ = 1, colorIdx_ = 0;
  uint64_t ver_ = 1;
  std::vector<Snap> undo_, redo_;
  bool modified_ = false;
  void touch(Part& p);
};
