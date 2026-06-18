#include "utils/formatador_txt.hpp"
#include <QDateTime>
#include <QTextStream>
#include <QTimeZone>

QString FormatadorTXT::formatar(const QVector<SegmentoTranscricao>& segs,
                                const QMap<QString, QString>& aliases,
                                const QString& titulo) const {
    QString out;
    QTextStream ts(&out);

    ts << (titulo.isEmpty() ? "TRANSCRICAO MEDICA" : titulo.toUpper()) << "\n";
    ts << "Data: " << QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm") << "\n";
    ts << "------------------------------------------\n\n";

    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        // INVARIANTE: seg.ts_ms e tempo Unix epoch absoluto (Foundation o seta com
        // currentMSecsSinceEpoch; persistido/recarregado intacto). Por isso o TXT
        // renderiza a DATA-HORA real da fala. (O FormatadorSRT, ao contrario, relativiza
        // ao 1o segmento por exigencia do formato SRT, que usa duracao-desde-o-inicio.)
        const QString carimbo =
            QDateTime::fromMSecsSinceEpoch(seg.ts_ms, QTimeZone::systemTimeZone())
                .toString("dd/MM/yyyy - HH:mm:ss.zzz");
        ts << carimbo << " | [" << nome << "]: " << seg.texto << "\n";
    }

    return out;
}
