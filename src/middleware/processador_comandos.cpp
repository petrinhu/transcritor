#include "middleware/processador_comandos.hpp"
#include <QRegularExpression>
#include <QDebug>

ProcessadorComandos::ProcessadorComandos(QObject* parent)
    : IProcessadorComandos(parent)
    , m_emLista(false)
{
    inicializarDicionario();
}

void ProcessadorComandos::inicializarDicionario() {
    // Comandos de Pontuação
    m_comandosEstruturais[" ponto "] = ". ";
    m_comandosEstruturais[" ponto final "] = ". ";
    m_comandosEstruturais[" vírgula "] = ", ";
    m_comandosEstruturais[" dois pontos "] = ": ";
    m_comandosEstruturais[" ponto e vírgula "] = "; ";
    m_comandosEstruturais[" interrogação "] = "? ";
    m_comandosEstruturais[" ponto de interrogação "] = "? ";
    m_comandosEstruturais[" exclamação "] = "! ";
    m_comandosEstruturais[" ponto de exclamação "] = "! ";
    
    // Comandos de Estrutura
    m_comandosEstruturais[" novo parágrafo "] = "\n\n";
    m_comandosEstruturais[" nova linha "] = "\n";
    m_comandosEstruturais[" pular linha "] = "\n";

    // Mapeamento de Seções Médicas (para conversão rápida)
    m_comandosEstruturais[" queixa principal "] = "\n\n## QUEIXA PRINCIPAL\n";
    m_comandosEstruturais[" histórico da doença "] = "\n\n## H.D.A.\n";
    m_comandosEstruturais[" hda "] = "\n\n## H.D.A.\n";
    m_comandosEstruturais[" antecedentes pessoais "] = "\n\n## ANTECEDENTES PESSOAIS\n";
    m_comandosEstruturais[" antecedentes familiares "] = "\n\n## ANTECEDENTES FAMILIARES\n";
    m_comandosEstruturais[" exame físico "] = "\n\n## EXAME FÍSICO\n";
    m_comandosEstruturais[" hipótese diagnóstica "] = "\n\n## HIPÓTESE DIAGNÓSTICA\n";
    m_comandosEstruturais[" conduta "] = "\n\n## CONDUTA\n";
    m_comandosEstruturais[" prescrição "] = "\n\n## PRESCRIÇÃO\n";
    m_comandosEstruturais[" evoluçao "] = "\n\n## EVOLUÇÃO\n";
}

QString ProcessadorComandos::processar(const QString& texto) {
    if (texto.isEmpty()) return texto;

    QString textoNormalizado = " " + texto.trimmed().toLower() + " ";

    // 1. Verificar comandos de ação pura (se o texto contém apenas o comando)
    if (textoNormalizado.contains(" apagar tudo ") || textoNormalizado.contains(" limpar tudo ")) {
        emit comandoLimparSolicitado();
        return QString();
    }
    
    if (textoNormalizado.contains(" copiar tudo ") || textoNormalizado.contains(" copiar transcrição ")) {
        emit comandoCopiarSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" salvar transcrição ") || textoNormalizado.contains(" exportar tudo ")) {
        emit comandoSalvarSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" pausar gravação ") || textoNormalizado.contains(" suspender gravação ")) {
        emit pausarSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" continuar gravação ") || textoNormalizado.contains(" retomar gravação ")) {
        emit continuarSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" apagar última ") || textoNormalizado.contains(" apagar frase ") || textoNormalizado.contains(" apagar anterior ") || textoNormalizado.contains(" corrigir anterior ")) {
        emit apagarUltimaSolicitado();
        return QString();
    }

    if (textoNormalizado.contains(" abrir ajuda ") || textoNormalizado.contains(" mostrar manual ") || textoNormalizado.contains(" abrir manual ") || textoNormalizado.contains(" comando de ajuda ")) {
        emit ajudaSolicitada();
        return QString();
    }

    // 2. Processar Seções (ex: "nova seção identificação")
    QString resultado = processarSecoes(texto);

    // 3. Processar Listas (ex: "iniciar lista", "próximo item")
    resultado = processarListas(resultado);

    // 4. Substituir comandos estruturais dentro do texto (pontuação, etc)
    for (auto it = m_comandosEstruturais.cbegin(); it != m_comandosEstruturais.cend(); ++it) {
        QRegularExpression re("\\b" + it.key().trimmed() + "\\b", QRegularExpression::CaseInsensitiveOption);
        resultado.replace(re, it.value());
    }

    // Limpeza de espaços extras
    resultado.replace(QRegularExpression("\\s+"), " ");
    resultado.replace(QRegularExpression("\\s+([\\.,;:!\\?])"), "\\1");

    return resultado.trimmed();
}

QString ProcessadorComandos::processarSecoes(const QString& texto) {
    QString res = texto;
    // Regex para detectar "nova seção [nome]" ou "título [nome]"
    QRegularExpression re("(?:nova seção|seção|título)\\s+([\\w\\s]+)", QRegularExpression::CaseInsensitiveOption);
    
    auto match = re.globalMatch(res);
    while (match.hasNext()) {
        auto m = match.next();
        QString nomeSecao = m.captured(1).trimmed().toUpper();
        res.replace(m.captured(0), "\n\n## " + nomeSecao + "\n");
    }
    return res;
}

QString ProcessadorComandos::processarListas(const QString& texto) {
    QString res = texto;
    
    // Iniciar lista
    if (res.contains("iniciar lista", Qt::CaseInsensitive) || res.contains("começar lista", Qt::CaseInsensitive)) {
        m_emLista = true;
        res.replace(QRegularExpression("(?:iniciar|começar) lista", QRegularExpression::CaseInsensitiveOption), "\n\n- ");
    }
    
    // Próximo item
    if (m_emLista && (res.contains("próximo item", Qt::CaseInsensitive) || res.contains("novo item", Qt::CaseInsensitive))) {
        res.replace(QRegularExpression("(?:próximo|novo) item", QRegularExpression::CaseInsensitiveOption), "\n- ");
    }
    
    // Fim da lista
    if (res.contains("encerrar lista", Qt::CaseInsensitive) || res.contains("fim da lista", Qt::CaseInsensitive)) {
        m_emLista = false;
        res.replace(QRegularExpression("(?:encerrar|fim da) lista", QRegularExpression::CaseInsensitiveOption), "\n\n");
    }
    
    return res;
}
