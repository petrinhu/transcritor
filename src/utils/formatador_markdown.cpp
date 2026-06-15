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
} // namespace

QString FormatadorMarkdown::formatar(const QVector<SegmentoTranscricao>& segs,
                                     const QMap<QString, QString>& aliases,
                                     const QString& titulo) const {
    QString out;
    QTextStream ts(&out);

    ts << "# " << (titulo.isEmpty() ? "Transcrição Médica" : titulo) << "\n\n";
    ts << "> **Data:** " << QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm")
       << "\n\n---\n\n";

    for (const auto& seg : segs) {
        QString nome = aliases.value(seg.falante_id, seg.falante_id);
        // ID-240: neutralizar chars perigosos em nome e texto antes de emitir Markdown.
        // Escapa HTML embarcado (<, >) e remove chars de controle (NUL, etc.).
        // Mantém o texto clínico legível; não é full-sanitization mas elimina vetores óbvios.
        auto sanitizar = [](const QString& s) -> QString {
            QString r;
            r.reserve(s.size());
            for (QChar c : s) {
                if (c == '<')
                    r += "&lt;";
                else if (c == '>')
                    r += "&gt;";
                else if (c == '[')
                    r += "\\["; // previne link MD: [txt](url)
                else if (c == ']')
                    r += "\\]";
                else if (c.unicode() < 0x20 && c != '\n' && c != '\t')
                    continue; // strip control
                else
                    r += c;
            }
            // Segunda passagem: bloquear esquemas URL perigosos (case-insensitive manual)
            auto bloquearEsquema = [](QString& s, const QString& esquema) {
                const QString upper = esquema.toUpper();
                QString resultado;
                int pos = 0;
                while (pos < s.size()) {
                    int idx = s.indexOf(esquema, pos, Qt::CaseInsensitive);
                    if (idx < 0) {
                        resultado += s.mid(pos);
                        break;
                    }
                    resultado += s.mid(pos, idx - pos) + "[URL_BLOQUEADA]";
                    pos = idx + esquema.size();
                }
                s = resultado;
            };
            bloquearEsquema(r, "javascript:");
            bloquearEsquema(r, "data:");
            bloquearEsquema(r, "vbscript:");
            return r;
        };
        ts << formatarTempo(seg.ts_ms) << " **" << sanitizar(nome) << "**: " << sanitizar(seg.texto)
           << "\n\n";
    }

    return out;
}
