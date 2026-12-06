#pragma once

#include <Luma/CRXSH/Common/Config.hpp>
#include <vector>
#include <thread>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <future>
#include <functional>
#include <atomic>
#include <cstdint>
#include <algorithm>

namespace Luma::CRXSH::Jobs {

class LUMA_API JobDispatcher {
public:
    explicit JobDispatcher(uint32_t threadCount = 0);
    ~JobDispatcher();

    // Non-copyable, non-movable
    JobDispatcher(const JobDispatcher&) = delete;
    JobDispatcher& operator=(const JobDispatcher&) = delete;
    JobDispatcher(JobDispatcher&&) = delete;
    JobDispatcher& operator=(JobDispatcher&&) = delete;

    [[nodiscard]] uint32_t getWorkerCount() const noexcept { return static_cast<uint32_t>(m_workers.size()); }

    // Enqueue a fire-and-forget or tracked void job
    void enqueue(std::function<void()> job);

    // Enqueue a job returning a future
    template <typename F, typename... Args>
    auto enqueueWithFuture(F&& f, Args&&... args)
        -> std::future<typename std::invoke_result<F, Args...>::type> {
        using return_type = typename std::invoke_result<F, Args...>::type;

        auto task = std::make_shared<std::packaged_task<return_type()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...)
        );

        std::future<return_type> res = task->get_future();
        enqueue([task]() { (*task)(); });
        return res;
    }

    // Parallel-for over an index range [start, end)
    template <typename Func>
    void parallelFor(size_t start, size_t end, Func&& func, size_t minChunkSize = 32) {
        if (start >= end) return;
        const size_t totalItems = end - start;

        // If single worker or few items, execute directly on current thread
        if (m_workers.empty() || totalItems <= minChunkSize) {
            for (size_t i = start; i < end; ++i) {
                func(i);
            }
            return;
        }

        const size_t numThreads = m_workers.size() + 1; // Workers + calling thread
        const size_t chunkSize = std::max(minChunkSize, (totalItems + numThreads - 1) / numThreads);
        const size_t numChunks = (totalItems + chunkSize - 1) / chunkSize;

        std::atomic<size_t> remainingChunks(numChunks);
        std::mutex completionMutex;
        std::condition_variable completionCv;

        for (size_t chunkIdx = 0; chunkIdx < numChunks; ++chunkIdx) {
            const size_t chunkStart = start + chunkIdx * chunkSize;
            const size_t chunkEnd = std::min(end, chunkStart + chunkSize);

            if (chunkIdx == numChunks - 1) {
                // Execute last chunk on current calling thread
                for (size_t i = chunkStart; i < chunkEnd; ++i) {
                    func(i);
                }
                if (remainingChunks.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                    std::lock_guard<std::mutex> lock(completionMutex);
                    completionCv.notify_one();
                }
            } else {
                enqueue([&func, chunkStart, chunkEnd, &remainingChunks, &completionMutex, &completionCv]() {
                    for (size_t i = chunkStart; i < chunkEnd; ++i) {
                        func(i);
                    }
                    if (remainingChunks.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                        std::lock_guard<std::mutex> lock(completionMutex);
                        completionCv.notify_one();
                    }
                });
            }
        }

        // Wait until all chunks are finished
        std::unique_lock<std::mutex> lock(completionMutex);
        completionCv.wait(lock, [&remainingChunks]() {
            return remainingChunks.load(std::memory_order_acquire) == 0;
        });
    }

    // Wait until all pending and currently running jobs complete
    void waitIdle();

    // Global default dispatcher
    static JobDispatcher& getInstance();

private:
    std::vector<std::thread> m_workers;
    std::queue<std::function<void()>> m_tasks;

    std::mutex m_queueMutex;
    std::condition_variable m_cv;
    std::condition_variable m_idleCv;

    std::atomic<bool> m_stop{false};
    std::atomic<size_t> m_activeJobs{0};
};

} // namespace Luma::CRXSH::Jobs
