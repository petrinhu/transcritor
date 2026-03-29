#ifndef THREAD_POOL_HPP
#define THREAD_POOL_HPP

#include <vector>
#include <queue>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <condition_variable>

/**
 * @brief Thread pool para processamento paralelo
 * 
 * Responsabilidade única: Gerenciar threads workers para tarefas assíncronas
 * 
 * Usa padrão Producer-Consumer com fila thread-safe.
 */
class ThreadPool {
public:
    /**
     * @brief Cria thread pool com N workers
     * @param numThreads Número de threads (default: núcleos da CPU)
     */
    explicit ThreadPool(size_t numThreads = 0);
    
    ~ThreadPool();

    /**
     * @brief Enfileira tarefa para execução assíncrona
     * @param task Função a executar
     * @return future com resultado da tarefa
     */
    template<typename F, typename... Args>
    auto enqueue(F&& f, Args&&... args) 
        -> std::future<typename std::invoke_result<F, Args...>::type>;

    /**
     * @brief Número de threads workers
     */
    size_t tamanho() const;

    /**
     * @brief Tarefas na fila
     */
    size_t tarefasPendentes() const;

private:
    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tarefas_;
    
    mutable std::mutex mutex_;
    std::condition_variable condicao_;
    
    bool parado_;
};

// Implementação do template (deve estar no header)
template<typename F, typename... Args>
auto ThreadPool::enqueue(F&& f, Args&&... args) 
    -> std::future<typename std::invoke_result<F, Args...>::type> 
{
    using ReturnType = typename std::invoke_result<F, Args...>::type;
    
    auto task = std::make_shared<std::packaged_task<ReturnType()>>(
        std::bind(std::forward<F>(f), std::forward<Args>(args)...)
    );
    
    std::future<ReturnType> result = task->get_future();
    
    {
        std::unique_lock<std::mutex> lock(mutex_);
        
        if (parado_) {
            throw std::runtime_error("ThreadPool: enqueue em pool parado");
        }
        
        tarefas_.emplace([task]() { (*task)(); });
    }
    
    condicao_.notify_one();
    return result;
}

#endif // THREAD_POOL_HPP
