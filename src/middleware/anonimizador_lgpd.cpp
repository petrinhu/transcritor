#include "middleware/anonimizador_lgpd.hpp"
#include <QDebug>

MascaradorPII::MascaradorPII() {
    inicializarRegras();
}

void MascaradorPII::inicializarRegras() {
    // ───────────────────────────────────────────────────────────────────────
    // ORDEM = fail-secure. As regras rodam em sequência (replace acumulativo).
    // Regra: token MAIOR / mais ESPECÍFICO primeiro, para não mascarar uma
    // subparte antes do padrão completo (defense-in-depth contra masking
    // parcial). Ref ID-210.
    //
    // Ordem dos numéricos contíguos:
    //   CNS (15 díg) → Celular-strict (11 díg, 9 após DDD) → CPF formatado →
    //   CPF (11 díg) → Telefone genérico.
    // Justificativa de cada precedência abaixo, em cada bloco.
    // ───────────────────────────────────────────────────────────────────────

    // 1. Cartão Nacional de Saúde (CNS) — 15 dígitos (ID-181).
    //    Vem PRIMEIRO entre os numéricos: \b\d{15}\b é o token de dígitos mais
    //    longo. Embora \b\d{11}\b não case no meio de 15 dígitos (não há word
    //    boundary entre dígitos), pôr o CNS antes é defense-in-depth e deixa a
    //    intenção explícita: nunca rotular subparte de um CNS como CPF.
    m_regras.append({QRegularExpression(R"(\b\d{15}\b)"), "[CNS_OCULTO]"});

    // 2. Celular brasileiro SEM hífen, com DDD e 9º dígito (11 díg, 3º = 9).
    //    DESAMBIGUAÇÃO crítica (ID-210): um celular '11999887766' tem 11 dígitos,
    //    exatamente como um CPF '12345678900'. Sem este padrão, o CPF-11 (\d{11})
    //    abaixo capturaria o celular e o rotularia como [CPF_OCULTO].
    //    Exigir o '9' logo após o DDD distingue o celular (3º dígito = 9) de um
    //    CPF real (cujo 3º dígito raramente é 9 — e quando for, ainda é PII
    //    mascarada, só o rótulo difere; fail-secure preservado).
    //    Roda ANTES do CPF-11 justamente para vencer a colisão.
    m_regras.append({QRegularExpression(R"(\b\(?\d{2}\)?\s?9\d{8}\b)"), "[TEL_OCULTO]"});

    // 3. CPF formatado (com pontuação) — antes do CPF sem pontuação.
    m_regras.append({QRegularExpression(R"(\b\d{3}\.\d{3}\.\d{3}-\d{2}\b)"), "[CPF_OCULTO]"});

    // 4. CPF sem pontuação — 11 dígitos contíguos isolados por \b nas duas pontas
    //    (não adjacente a outros dígitos). Cobre "12345678900".
    m_regras.append({QRegularExpression(R"(\b\d{11}\b)"), "[CPF_OCULTO]"});

    // 5. RG (padrão comum brasileiro).
    m_regras.append({QRegularExpression(R"(\b\d{1,2}\.\d{3}\.\d{3}-[\dX]\b)",
                                        QRegularExpression::CaseInsensitiveOption),
                     "[RG_OCULTO]"});

    // 6. Telefone/Celular genérico (Brasil) — POR ÚLTIMO entre os numéricos.
    //    a) Com hífen: DDD opcional + 4-5 díg + hífen + 4 díg. Cobre
    //       "(11) 99988-7766", "99988-7766", "3322-4455".
    //    b) Sem hífen, com DDD: 8-9 dígitos após o DDD. Cobre telefone FIXO sem
    //       hífen "1133224455" (10 díg). NÃO recaptura celular-11 (já virou
    //       [TEL_OCULTO] no passo 2) nem CPF-11 (já virou [CPF_OCULTO] no passo 4).
    //    \b ancora ambas as pontas em todos os padrões.
    m_regras.append({QRegularExpression(R"(\b\(?\d{2}\)?\s?\d{4,5}-\d{4}\b)"), "[TEL_OCULTO]"});
    m_regras.append({QRegularExpression(R"(\b\(?\d{2}\)?\s?\d{8,9}\b)"), "[TEL_OCULTO]"});

    // 7. Datas de Nascimento (ex: "nascido em 01/01/2000").
    m_regras.append({QRegularExpression(R"(\b\d{2}/\d{2}/\d{4}\b)"), "[DATA_OCULTA]"});

    // 8. Nomes após cabeçalhos comuns (Heurística de contexto médico).
    //
    // LIMITE DE COBERTURA (ID-225): masking por regex captura apenas nomes em
    // contexto estruturado (cabeçalhos como 'Paciente:', 'Nome:'). Nomes citados
    // solto no corpo clínico escapam — regex não substitui NLP real.
    // Mitigação: o export é tratado como dado de saúde (ID-171) e a saída segue
    // sob LGPD art.5 I (MascaradorPII é pseudonimizador, não anonimizador).
    //
    // Tentar desidentificar texto livre por capitalização geraria false positives
    // massivos (toda palavra com Maiúscula no início de frase ou termo próprio
    // viraria [NOME_OCULTO]) — pior que o limite atual, pois corromperia o laudo
    // médico sem ganho de privacidade. Por isso NÃO se cobre o corpo livre.
    // 8. Cabeçalhos FORMAIS com dois-pontos (ex: "Paciente: João Silva").
    // ID-209/W4: anti-ReDoS — {1,3} limitado, separador de espaço literal (sem \s* aninhado).
    // Cobre SÓ o caso com ':' para não sobrepor o padrão 8b (corpo do texto sem ':').
    m_regras.append({QRegularExpression("(?i)(?:paciente:|médico:|doutor:|doutora:)\\s+(?-i)([A-ZÀ-"
                                        "Ý][a-zà-ÿ]+(?:\\s+[A-ZÀ-Ý][a-zà-ÿ]+){1,3})"),
                     "[NOME_OCULTO]"});

    // 8b. Padrão COMPLEMENTAR (ID-225): nome próprio logo após os substantivos
    //     de atendimento "paciente"/"prontuário" SEM dois-pontos (ex: "o paciente
    //     João Silva foi atendido"). Complementa o item 8 — não o substitui.
    //
    //     Decisões de robustez (validadas empiricamente, ver relatório ID-225):
    //     - Anti-ReDoS (ID-209): quantificador LIMITADO {0,2} (no máximo 3 palavras
    //       no nome), SEM quantificadores aninhados com * ou + sobre o mesmo átomo.
    //       O grupo interno é não-capturante e exige um espaço literal + palavra,
    //       eliminando ambiguidade de backtracking.
    //     - Grupo do nome é case-SENSITIVE de propósito (SEM CaseInsensitiveOption):
    //       exigir Inicial Maiúscula real evita false-positive em verbos minúsculos
    //       ("o paciente reportou dor" NÃO é mascarado). A âncora aceita maiúscula
    //       inicial via [Pp] para casar tanto "paciente" quanto "Paciente".
    //     - Classe com acentos latinos PT-BR ([A-ZÀ-Ý]/[a-zà-ÿ]): sem isso,
    //       "João"/"Conceição" vazariam parcialmente (o acento quebra [A-Z][a-z]+ e
    //       o sufixo do nome escaparia do masking — vazamento de PII).
    //     A substituição preserva o contexto "paciente"/"prontuário" e oculta só o nome.
    m_regras.append(
        {QRegularExpression(
             R"(([Pp]aciente|[Pp]rontu[áa]rio)\s+([A-ZÀ-Ý][a-zà-ÿ]+(?: [A-ZÀ-Ý][a-zà-ÿ]+){0,2}))"),
         R"(\1 [NOME_OCULTO])"});

    // 9. E-mails.
    m_regras.append({QRegularExpression("\\b[A-Z0-9._%+-]+@[A-Z0-9.-]+\\.[A-Z]{2,}\\b",
                                        QRegularExpression::CaseInsensitiveOption),
                     "[EMAIL_OCULTO]"});
}

QString MascaradorPII::anonimizar(const QString& texto) {
    if (texto.isEmpty())
        return texto;

    QString resultado = texto;

    for (const auto& regra : m_regras) {
        resultado.replace(regra.padrao, regra.placeholder);
    }

    return resultado;
}
