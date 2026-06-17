#pragma once

#include <QString>

/**
 * @class LinhaProvisoria
 * @brief Máquina de estado pura da LINHA PROVISÓRIA ao vivo (ID-347).
 *
 * Camada: Frontend (lógica de UI desacoplada do widget — headless-testável).
 *
 * O backend emite `transcricaoIntermediaria(textoParcial)` enquanto o usuário fala:
 * texto provisório que CRESCE e SUBSTITUI o anterior (não acumula). A UI mantém esse
 * parcial como o ÚLTIMO bloco do editor, em itálico + cor suave, SEM timestamp e SEM
 * falante. Quando a frase finaliza, `novaTranscricao` (FINAL) chega e o parcial é
 * trocado pelo texto definitivo (append normal). Ao parar/recarregar a sessão, o
 * parcial some sem deixar bloco órfão.
 *
 * A invariante crítica é: NUNCA pode haver mais de UM bloco provisório no editor.
 * Cada evento (parcial novo, final, limpeza) decide se o bloco provisório ANTERIOR
 * deve ser removido do QTextEdit antes da próxima inserção. Essa decisão é a única
 * lógica de fato sujeita a erro (off-by-one de bloco) — por isso vive aqui, pura e
 * testável, e a `JanelaPrincipal` apenas executa o `QTextCursor` conforme o veredito.
 *
 * Sem QObject e sem dependência de Qt Widgets — só `QString` (valor). O estado é um
 * único `bool` (ativo_) espelhando "o último bloco do editor é o provisório".
 */
class LinhaProvisoria {
public:
    /// true se há uma linha provisória ativa (o último bloco do editor é provisório).
    [[nodiscard]] bool ativa() const { return ativo_; }

    /**
     * @brief Chegou um texto parcial novo (`transcricaoIntermediaria`).
     *
     * Substitui o parcial anterior no lugar. Se já havia uma linha provisória ativa,
     * o chamador deve REMOVER o bloco provisório anterior antes de inserir o novo —
     * é exatamente o booleano retornado. Após a inserção, há (de novo) uma linha
     * provisória ativa.
     *
     * @return true se o bloco provisório anterior deve ser removido antes de inserir.
     */
    [[nodiscard]] bool aoReceberParcial() {
        const bool removerAnterior = ativo_;
        ativo_ = true;
        return removerAnterior;
    }

    /**
     * @brief A frase finalizou (`novaTranscricao` FINAL) ou a sessão vai limpar.
     *
     * O parcial deixa de existir: o chamador deve remover o bloco provisório (se
     * houver) ANTES do append final / da limpeza, para o definitivo não ficar no
     * meio do provisório nem sobrar bloco órfão. Após esta chamada não há linha
     * provisória ativa.
     *
     * @return true se um bloco provisório precisa ser removido do editor.
     */
    [[nodiscard]] bool aoFinalizar() {
        const bool removerBloco = ativo_;
        ativo_ = false;
        return removerBloco;
    }

    /**
     * @brief Reset duro do estado (ex.: editor inteiro foi `clear()`).
     *
     * Use quando o documento foi zerado por fora (nova sessão, sessão carregada):
     * não há bloco a remover porque o editor já está vazio, só zera o flag.
     */
    void resetar() { ativo_ = false; }

private:
    bool ativo_ = false;
};
