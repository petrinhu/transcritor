#include "frontend/gate_revisao_falantes.hpp"

#include <QRegularExpression>

bool GateRevisaoFalantes::ehRotuloGenerico(const QString& displayName) {
    // Ancorado (^...$) e case-insensitive: pessoa_<n>, PACIENTE_<n>, MANUAL_<n> ou
    // Desconhecido. R2-T1: pessoa_<n> é o rótulo genérico do clustering puro — ainda NÃO
    // nomeado pelo usuário, logo pendente de revisão antes do export. PACIENTE_<n> é
    // mantido por compatibilidade com sessões/bancos antigos. Rótulos clínicos reais
    // ("Paciente", "Acompanhante", "Mãe do paciente") NÃO casam.
    static const QRegularExpression re(
        QStringLiteral("^(?:pessoa_\\d+|PACIENTE_\\d+|MANUAL_\\d+|Desconhecido)$"),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(displayName).hasMatch();
}

QStringList GateRevisaoFalantes::pendentes(const QVector<SegmentoTranscricao>& segmentos,
                                           const QMap<QString, QString>& aliases) {

    QStringList pend;
    QStringList vistos; // ordem de primeira ocorrência, sem duplicar
    for (const auto& seg : segmentos) {
        if (vistos.contains(seg.falante_id))
            continue;
        vistos.append(seg.falante_id);

        const QString display = aliases.value(seg.falante_id, seg.falante_id);
        if (ehRotuloGenerico(display))
            pend.append(seg.falante_id);
    }
    return pend;
}

QVector<SegmentoTranscricao>
GateRevisaoFalantes::filtrarDescartados(const QVector<SegmentoTranscricao>& segmentos,
                                        const QStringList& descartados) {

    if (descartados.isEmpty())
        return segmentos;

    QVector<SegmentoTranscricao> filtrados;
    filtrados.reserve(segmentos.size());
    for (const auto& seg : segmentos) {
        if (!descartados.contains(seg.falante_id))
            filtrados.append(seg);
    }
    return filtrados;
}
