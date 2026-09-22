#include "ScopePrompt.h"

#include <QMessageBox>
#include <QPushButton>

namespace scopeprompt
{

namespace
{
// Function-local static rather than a namespace-scope global: it is
// constructed on first use, so no other static's constructor can observe it
// half-built, and it is reachable only through the two functions below.
Asker& override()
{
    static Asker asker;
    return asker;
}
} // namespace

void setAskerForTests(Asker asker)
{
    override() = std::move(asker);
}

std::optional<occurrence::Scope>
askScope(QWidget* parent, occurrence::Verb verb, const QString& label)
{
    if (override().scope)
        return override().scope(verb, label);

    QMessageBox box(parent);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QObject::tr("A repeating block"));
    box.setText(occurrence::question(verb, label));
    // "Only this one" is the default: Enter never reaches past this block.
    // The wider answer carries the destructive role where it destroys
    // (delete, stop repeating) and a plain action role where it only moves,
    // so a platform that orders buttons by role places it honestly.
    QPushButton* one = box.addButton(occurrence::thisOnlyLabel(),
                                     QMessageBox::AcceptRole);
    QPushButton* all = box.addButton(occurrence::followingLabel(),
                                     verb == occurrence::Verb::Move
                                         ? QMessageBox::ActionRole
                                         : QMessageBox::DestructiveRole);
    QPushButton* cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(one);
    box.setEscapeButton(cancel);
    box.exec();

    if (box.clickedButton() == one)
        return occurrence::Scope::ThisOnly;
    if (box.clickedButton() == all)
        return occurrence::Scope::ThisAndFollowing;
    return std::nullopt;
}

std::optional<occurrence::MovedOnes> askAboutMovedOnes(QWidget* parent, int n)
{
    if (override().movedOnes)
        return override().movedOnes(n);

    QMessageBox box(parent);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QObject::tr("Moved by hand"));
    box.setText(occurrence::movedOnesQuestion(n));
    // Keep is the default: Enter never deletes what the user placed.
    QPushButton* keep = box.addButton(occurrence::keepMovedLabel(),
                                      QMessageBox::AcceptRole);
    QPushButton* remove = box.addButton(occurrence::removeMovedLabel(),
                                        QMessageBox::DestructiveRole);
    QPushButton* cancel = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(keep);
    box.setEscapeButton(cancel);
    box.exec();

    if (box.clickedButton() == keep)
        return occurrence::MovedOnes::Keep;
    if (box.clickedButton() == remove)
        return occurrence::MovedOnes::Remove;
    return std::nullopt;
}

} // namespace scopeprompt
