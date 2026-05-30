#include "middleware/anonimizador_lgpd.hpp"
#include <QDebug>

AnonimizadorLGPD::AnonimizadorLGPD() {
    inicializarRegras();
}

void AnonimizadorLGPD::inicializarRegras() {
    // 1. CPF (formatado e não formatado)
    m_regras.append({QRegularExpression("\\b\\d{3}\\.\\d{3}\\.\\d{3}-\\d{2}\\b"), "[CPF_OCULTO]"});
    m_regras.append({QRegularExpression("\\b\\d{11}\\b"), "[CPF_OCULTO]"});

    // 2. RG (padrão comum brasileiro)
    m_regras.append({QRegularExpression("\\b\\d{1,2}\\.\\d{3}\\.\\d{3}-[\\dX]\\b", QRegularExpression::CaseInsensitiveOption), "[RG_OCULTO]"});

    // 3. Telefone/Celular (Brasil)
    m_regras.append({QRegularExpression("(?:\\(?\\d{2}\\)?\\s?)?9?\\d{4}-\\d{4}"), "[TEL_OCULTO]"});

    // 4. Datas de Nascimento (ex: "nascido em 01/01/2000")
    m_regras.append({QRegularExpression("\\b\\d{2}/\\d{2}/\\d{4}\\b"), "[DATA_OCULTA]"});

    // 5. Nomes após cabeçalhos comuns (Heurística de contexto médico)
    m_regras.append({QRegularExpression("(?:paciente|paciente:)\\s+([A-Z][a-z]+\\s*){2,}", QRegularExpression::CaseInsensitiveOption), "Paciente: [NOME_OCULTO]"});
    m_regras.append({QRegularExpression("(?:médico|doutor|doutora|médico:)\\s+([A-Z][a-z]+\\s*){2,}", QRegularExpression::CaseInsensitiveOption), "Médico: [NOME_OCULTO]"});

    // 6. E-mails
    m_regras.append({QRegularExpression("\\b[A-Z0-9._%+-]+@[A-Z0-9.-]+\\.[A-Z]{2,}\\b", QRegularExpression::CaseInsensitiveOption), "[EMAIL_OCULTO]"});

    // 7. Cartão Nacional de Saúde (CNS) — 15 dígitos (ID-181)
    //    \b...\b garante token exato de 15 dígitos; não colide com o CPF (\d{11})
    //    porque um mesmo token nunca tem 11 e 15 dígitos simultaneamente.
    m_regras.append({QRegularExpression(R"(\b\d{15}\b)"), "[CNS_OCULTO]"});
}

QString AnonimizadorLGPD::anonimizar(const QString& texto) {
    if (texto.isEmpty()) return texto;

    QString resultado = texto;

    for (const auto& regra : m_regras) {
        resultado.replace(regra.padrao, regra.placeholder);
    }

    return resultado;
}
