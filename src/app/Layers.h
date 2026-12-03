#pragma once
#include <QTreeWidget>

/// Árvore de camadas: arrastar e soltar (só dentro dela) para reordenar e pôr em pastas
class LayerTree : public QTreeWidget {
  Q_OBJECT
 public:
  enum Role { KindRole = Qt::UserRole, IdRole = Qt::UserRole + 1 };
  explicit LayerTree(QWidget* parent = nullptr);
  static bool isFolder(const QTreeWidgetItem* it) { return it && it->data(0, KindRole).toBool(); }
  static int itemId(const QTreeWidgetItem* it) { return it ? it->data(0, IdRole).toInt() : 0; }
  QTreeWidgetItem* findItem(bool folder, int id) const;
 signals:
  void dropped();  // emitida (fila) depois que o Qt moveu os itens
 protected:
  void dropEvent(QDropEvent* e) override;
  void dragMoveEvent(QDragMoveEvent* e) override;
};
