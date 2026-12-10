// Builds a realistic planner (about 3 months of use) and prints it as the PUT /planner body.
#include "AppData.h"
#include "JsonStore.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    AppData d; d.seedDefaults();
    const auto acts = d.activities(); const auto cats = d.categories();
    const QDate today = QDate::currentDate();
    int ev = 0, seg = 0, tasks = 0;
    for (int off = -90; off <= 14; ++off) {
        const QDate day = today.addDays(off);
        const int starts[] = {7*60, 9*60, 11*60, 13*60+30, 15*60, 17*60, 19*60+30};
        for (int i = 0; i < 7; ++i) {
            const int len = 45 + ((off + 100) * 7 + i * 13) % 60;
            const QString id = d.addEvent(day, starts[i], starts[i] + len, acts[(i + off + 100) % acts.size()].id);
            if (id.isEmpty()) continue; ++ev;
            if (off < 0 && (i + off) % 4 != 0) {
                Segment s; s.start = QDateTime(day, QTime(0,0)).addSecs(starts[i]*60 + 120);
                s.end = s.start.addSecs((len - 10) * 60);
                if (d.appendSegment(id, s)) ++seg;
            }
        }
    }
    for (int i = 0; i < 70; ++i) {
        const QString id = d.addTask(QStringLiteral("Task %1: write up section and review notes").arg(i + 1),
                                     cats[i % cats.size()].id,
                                     i % 3 ? today.addDays(i % 21 - 5) : QDate());
        if (!id.isEmpty()) ++tasks;
        if (i % 5 == 0) d.setTaskDone(id, true);
    }
    QJsonObject body{{"baseRevision", 0}, {"force", true}, {"data", JsonStore::toJsonObject(d)}};
    QTextStream(stdout) << QJsonDocument(body).toJson(QJsonDocument::Compact);
    QTextStream(stderr) << "events " << ev << " segments " << seg << " tasks " << tasks << "\n";
}
