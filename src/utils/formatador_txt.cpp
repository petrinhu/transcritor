#include "utils/formatador_txt.hpp"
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

QString FormatadorTXT::formatar(const std::vector<Segmento>& segmentos, const QString& titulo) {
    QString out;
    QTextStream ts(&out);

    ts << (titulo.isEmpty() ? "TRANSCRICAO MEDICA" : titulo.toUpper()) << "\n";
    ts << "Data: " << QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm") << "\n";
    ts << "------------------------------------------\n\n";

    for (const auto& s : segmentos) {
        ts << formatarTempo(s.timestampMs) << " " << s.falante << ": " << s.texto << "\n";
    }

    return out;
}
