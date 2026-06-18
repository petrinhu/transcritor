#include "utils/formatador_srt.hpp"
#include <QTextStream>
#include <algorithm>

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
} // namespace

QString FormatadorSRT::formatar(const QVector<SegmentoTranscricao>& segs,
                                const QMap<QString, QString>& aliases,
                                const QString& /*titulo*/) const {
    QString out;
    QTextStream ts(&out);

    // ts_ms e epoch absoluto (vide FormatadorTXT). SRT exige timecode RELATIVO
    // (duracao-desde-o-inicio), entao ancoramos no 1o segmento (mais cedo) = 00:00:00.
    const int64_t ancora = segs.isEmpty() ? 0 : segs.front().ts_ms;

    int contador = 1;
    for (qsizetype i = 0; i < segs.size(); ++i) {
        const auto& seg = segs[i];
        int64_t t_inicio = std::max<int64_t>(0, seg.ts_ms - ancora);
        // Se houver próximo segmento, o fim é o início do próximo. Senão, +2 segundos.
        int64_t t_fim = (i + 1 < segs.size()) ? std::max<int64_t>(0, segs[i + 1].ts_ms - ancora)
                                              : t_inicio + 2000;

        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        // ID-240: neutralizar tags HTML em nome/texto (players com markup libass/VLC).
        auto esc = [](const QString& s) {
            QString r;
            r.reserve(s.size());
            for (QChar c : s) {
                if (c == '<')
                    r += "&lt;";
                else if (c == '>')
                    r += "&gt;";
                else
                    r += c;
            }
            return r;
        };
        ts << contador++ << "\n";
        ts << formatarTempoSRT(t_inicio) << " --> " << formatarTempoSRT(t_fim) << "\n";
        ts << esc(nome) << ": " << esc(seg.texto) << "\n\n";
    }

    return out;
}
