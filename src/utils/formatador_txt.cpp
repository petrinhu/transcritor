#include "utils/formatador_txt.hpp"
#include <QDateTime>
#include <QTextStream>

QString FormatadorTXT::formatar(const QVector<SegmentoTranscricao>& segs,
                                const QMap<QString,QString>&        aliases,
                                const QString&                      titulo) const {
    QString out;
    QTextStream ts(&out);

    ts << (titulo.isEmpty() ? "TRANSCRICAO MEDICA" : titulo.toUpper()) << "\n";
    ts << "Data: " << QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm") << "\n";
    ts << "------------------------------------------\n\n";

    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        ts << seg.toDisplayString(nome) << "\n";
    }

    return out;
}
