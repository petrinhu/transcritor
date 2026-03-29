#include "utils/formatador_srt.hpp"
#include <QTextStream>

namespace {
    QString formatarTempoSRT(int64_t ms) {
        int64_t msec = ms % 1000;
        int64_t s = (ms / 1000) % 60;
        int64_t m = (ms / 60000) % 60;
        int64_t h = ms / 3600000;
        return QString("%1:%2:%3,%4")
            .arg(h, 2, 10, QChar('0'))
            .arg(m, 2, 10, QChar('0'))
            .arg(s, 2, 10, QChar('0'))
            .arg(msec, 3, 10, QChar('0'));
    }
}

QString FormatadorSRT::formatar(const std::vector<Segmento>& segmentos, const QString&) {
    QString out;
    QTextStream ts(&out);

    int contador = 1;
    for (size_t i = 0; i < segmentos.size(); ++i) {
        const auto& s = segmentos[i];
        int64_t t_inicio = s.timestampMs;
        // Se houver próximo segmento, o fim é o início do próximo. Senão, +2 segundos.
        int64_t t_fim = (i + 1 < segmentos.size()) ? segmentos[i+1].timestampMs : t_inicio + 2000;

        ts << contador++ << "\n";
        ts << formatarTempoSRT(t_inicio) << " --> " << formatarTempoSRT(t_fim) << "\n";
        ts << s.falante << ": " << s.texto << "\n\n";
    }

    return out;
}
