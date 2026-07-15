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

// ID-397: seg.ts_ms marca o FECHAMENTO da janela de audio (fim da fala), nao
// o inicio (contrato Foundation formalizado pelo ID-373, que introduziu
// duracao_ms = duracao REAL do PCM da janela). Sem essa correcao a legenda
// inteira ficava deslocada pra frente por uma janela inteira.
//
// Segmentos legados (duracao_ms == 0, gravados antes do ID-373) nao carregam
// a duracao real: para eles preserva-se o comportamento antigo (ts_ms tratado
// como inicio da fala, fim derivado do inicio do proximo segmento) para nao
// quebrar nem gerar timecode negativo em sessoes ja persistidas.
int64_t inicioRealMs(const SegmentoTranscricao& seg) {
    return seg.duracao_ms > 0 ? seg.ts_ms - seg.duracao_ms : seg.ts_ms;
}

int64_t fimRealMs(const SegmentoTranscricao& seg, const SegmentoTranscricao* proximo) {
    if (seg.duracao_ms > 0) {
        return seg.ts_ms; // ts_ms = fim real da janela (contrato Foundation, ID-373)
    }
    // Fallback legado: fim = inicio (real) do proximo segmento, ou +2s se ultimo.
    return proximo ? inicioRealMs(*proximo) : inicioRealMs(seg) + 2000;
}
} // namespace

QString FormatadorSRT::formatar(const QVector<SegmentoTranscricao>& segs,
                                const QMap<QString, QString>& aliases,
                                const QString& /*titulo*/) const {
    QString out;
    QTextStream ts(&out);

    // ts_ms e epoch absoluto (vide FormatadorTXT). SRT exige timecode RELATIVO
    // (duracao-desde-o-inicio), entao ancoramos no INICIO REAL da 1a fala
    // (nao no fechamento da janela) = 00:00:00.
    const int64_t ancora = segs.isEmpty() ? 0 : inicioRealMs(segs.front());

    int contador = 1;
    for (qsizetype i = 0; i < segs.size(); ++i) {
        const auto& seg = segs[i];
        const SegmentoTranscricao* proximo = (i + 1 < segs.size()) ? &segs[i + 1] : nullptr;
        int64_t t_inicio = std::max<int64_t>(0, inicioRealMs(seg) - ancora);
        int64_t t_fim = std::max<int64_t>(0, fimRealMs(seg, proximo) - ancora);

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
