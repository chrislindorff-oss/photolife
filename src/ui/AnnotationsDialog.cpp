#include "ui/AnnotationsDialog.h"

#include "ui/DialogParts.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QVBoxLayout>

namespace pl {

bool editAnnotations(QWidget *parent, const QString &title, const QString &intro, QHash<QString, QString> &values,
                     QString *text)
{
    auto tr = [](const char *s) { return QCoreApplication::translate("pl::AnnotationsDialog", s); };
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setObjectName(QStringLiteral("annotationsDialog"));
    auto *annotations = dialogSection(tr("iNaturalist annotations"), &dialog);
    struct Field
    {
        const char *key;
        const char *label;
        QStringList choices;
    };
    const QList<Field> fields = {
        {"sex", "Sex:", {QStringLiteral("Female"), QStringLiteral("Male"), QStringLiteral("Cannot Be Determined")}},
        {"lifeStage", "Life stage:",
         {QStringLiteral("Adult"), QStringLiteral("Juvenile"), QStringLiteral("Subimago"), QStringLiteral("Teneral"),
          QStringLiteral("Nymph"), QStringLiteral("Pupa"), QStringLiteral("Larva"), QStringLiteral("Egg")}},
        {"alive", "Alive or dead:", {QStringLiteral("Alive"), QStringLiteral("Dead"), QStringLiteral("Cannot Be Determined")}},
        {"flowers", "Flowers and fruits:",
         {QStringLiteral("Flowers"), QStringLiteral("Flower Buds"), QStringLiteral("Fruits or Seeds"),
          QStringLiteral("No Flowers or Fruits")}},
    };
    auto *form = new QFormLayout(annotations);
    QList<QComboBox *> boxes;
    for (const Field &f : fields) {
        auto *box = new QComboBox(annotations);
        box->addItem(tr("Not noted"), QString());
        for (const QString &c : f.choices)
            box->addItem(tr(c.toUtf8().constData()), c);
        box->setCurrentIndex(std::max(0, box->findData(values.value(QLatin1String(f.key)))));
        form->addRow(tr(f.label), box);
        boxes << box;
    }
    QPlainTextEdit *edit = nullptr;
    QGroupBox *note = nullptr;
    if (text) {
        note = dialogSection(tr("Note"), &dialog);
        edit = new QPlainTextEdit(*text, note);
        edit->setObjectName(QStringLiteral("annotationsNote"));
        edit->setPlaceholderText(tr("Anything else: behaviour, habitat, what it was on\u2026"));
        edit->setTabChangesFocus(true);
        edit->setMaximumHeight(90);
        auto *noteLayout = new QVBoxLayout(note);
        noteLayout->addWidget(edit);
    }
    auto *label = dialogIntro(intro, &dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setSpacing(10);
    layout->addWidget(label);
    layout->addWidget(annotations);
    if (note)
        layout->addWidget(note);
    layout->addWidget(buttons);
    fitToWidth(&dialog, 460);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    for (int i = 0; i < fields.size(); ++i) {
        const QString v = boxes.at(i)->currentData().toString();
        if (v.isEmpty())
            values.remove(QLatin1String(fields.at(i).key));
        else
            values.insert(QLatin1String(fields.at(i).key), v);
    }
    if (text)
        *text = edit->toPlainText().trimmed();
    return true;
}

} // namespace pl
