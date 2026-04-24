#pragma once

#include "foundation/EngineMetadata.hpp"
#include "foundation/IMotorTranscricao.hpp"

#include <memory>
#include <vector>

/**
 * @brief Port: contrato de criação e descoberta de engines STT.
 *
 * Camada: Foundation (porta de saída para Backend)
 * Implementado por: EngineRegistry
 * ISP: 3 métodos — criar, verificar, listar.
 *
 * Responsabilidade:
 * - Criar instâncias de IMotorTranscricao pelo identificador
 * - Verificar disponibilidade de um engine
 * - Listar todos os engines registrados com metadados
 */
class IEngineFactory {
public:
    virtual ~IEngineFactory() = default;

    /**
     * @brief Cria uma nova instância de motor de transcrição.
     *
     * @param key Identificador do engine (ex: "whisper", "pyannote")
     * @return unique_ptr para o motor, ou nullptr se key não encontrada
     */
    virtual std::unique_ptr<IMotorTranscricao> criar(const QString& key) = 0;

    /**
     * @brief Verifica se um engine está registrado.
     *
     * @param key Identificador do engine
     * @return true se o engine existe e pode ser criado
     */
    virtual bool temEngine(const QString& key) const = 0;

    /**
     * @brief Lista todos os engines registrados com seus metadados.
     *
     * @return Vector de EngineMetadata para cada engine disponível
     */
    virtual std::vector<EngineMetadata> listarEngines() const = 0;
};
