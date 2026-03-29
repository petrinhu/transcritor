#include "middleware/thread_pool.hpp"
#include <QDebug>

/**
 * @file thread_pool.cpp
 * @brief Implementação do thread pool
 * 
 * Camada: Middleware
 * Responsabilidade: Gerenciar workers para processamento paralelo
 */

ThreadPool::ThreadPool(size_t numThreads)
    : parado_(false)
{
    // Usa número de núcleos se não especificado
    if (numThreads == 0) {
        numThreads = std::thread::hardware_concurrency();
        if (numThreads == 0) {
            numThreads = 4;  // Fallback seguro
        }
    }
    
    qDebug() << "ThreadPool: Criando" << numThreads << "workers";
    
    workers_.reserve(numThreads);
    
    for (size_t i = 0; i < numThreads; ++i) {
        workers_.emplace_back([this] {
            while (true) {
                std::function<void()> tarefa;
                
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    
                    condicao_.wait(lock, [this] {
                        return parado_ || !tarefas_.empty();
                    });
                    
                    if (parado_ && tarefas_.empty()) {
                        return;
                    }
                    
                    tarefa = std::move(tarefas_.front());
                    tarefas_.pop();
                }
                
                tarefa();
            }
        });
    }
}

ThreadPool::~ThreadPool() {
    {
        std::unique_lock<std::mutex> lock(mutex_);
        parado_ = true;
    }
    
    condicao_.notify_all();
    
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    
    qDebug() << "ThreadPool: Destruido";
}

size_t ThreadPool::tamanho() const {
    return workers_.size();
}

size_t ThreadPool::tarefasPendentes() const {
    std::unique_lock<std::mutex> lock(mutex_);
    return tarefas_.size();
}
