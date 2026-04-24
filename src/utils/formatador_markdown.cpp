#include "utils/formatador_markdown.hpp"
#include <QDateTime>
#include <QTextStream>

namespace {
    QString formatarTempo(int64_t ms) {
        int64_t s = (ms / 1000) % 60;
        int64_t m = (ms / 60000) % 60;
        int64_t h = ms / 3600000;
        return QString("[%1:%2:%3]")
            .arg(h, 2, 10, QChar('0'))
            .arg(m, 2, 10, QChar('0'))
            .arg(s, 2, 10, QChar('0'));
    }
}

QString FormatadorMarkdown::formatar(const QVector<SegmentoTranscricao>& segs,
                                     const QMap<QString,QString>&        aliases,
                                     const QString&                      titulo) const {
    QString out;
    QTextStream ts(&out);

    ts << "# " << (titulo.isEmpty() ? "Transcrição Médica" : titulo) << "\n\n";
    ts << "> **Data:** " << QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm") << "\n\n---\n\n";

    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        ts << formatarTempo(seg.ts_ms) << " **" << nome << "**: " << seg.texto << "\n\n";
    }

    return out;
}
