// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "controls.h"

namespace sw
{
// Searches a flat choice list both inline while typing in the closed editable
// combo box and inside the opened dropdown popup.
class SearchableCombo : public Combo
{
public:
    explicit SearchableCombo(const QString &searchHint, QWidget *parent = nullptr);
    void showPopup() override;
    void hidePopup() override;

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    QString hint;
    QPointer<QFrame> popup;
    QLineEdit *search = nullptr;
    QListView *matches = nullptr;
    QLabel *matchCount = nullptr;
    QSortFilterProxyModel *filtered = nullptr;

    QPointer<QFrame> inlinePopup;
    QListView *inlineMatches = nullptr;
    QLabel *inlineMatchCount = nullptr;
    QSortFilterProxyModel *inlineFiltered = nullptr;
    QPointer<QLineEdit> hookedEditor;
    QPointer<QWidget> hookedWindow;
    QString inlineBackup;
    bool inlineActive = false;

    void hookEditor();
    void buildPopup();
    void buildInlinePopup();
    void positionPopup(QFrame *frame, int maxHeight);
    void updateMatches();
    void updateInlineMatches();
    void showInlinePopup(const QString &query);
    void hideInlinePopup();
    void choose(const QModelIndex &index);
    void chooseInline(const QModelIndex &index);
};
}
