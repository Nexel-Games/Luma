#include <Luma/CRXSH/Jobs/JobDispatcher.hpp>

namespace Luma::CRXSH::Jobs {

JobDispatcher::JobDispatcher(uint32_t threadCount) {
    if (threadCount == 0) {
        const unsigned int hw = std::thread::hardware_concurrency();
        threadCount = (hw > 1) ? (hw - 1) : 1; // Leave 1 core for main loop
    }

    m_workers.reserve(threadCount);
    for (uint32_t i = 0; i < threadCount; ++i) {
        m_workers.emplace_back([this]() {
            while (true) {
                std::function<void()> task;
                {
                    std::unique_lock<std::mutex> lock(m_queueMutex);
                    m_cv.wait(lock, [this]() {
                        return m_stop.load(std::memory_order_relaxed) || !m_tasks.empty();
                    });

                    if (m_stop.load(std::memory_order_relaxed) && m_tasks.empty()) {
                        return;
                    }

                    task = std::move(m_tasks.front());
                    m_tasks.pop();
                }

                // Execute task outside lock
                task();

                // Decrement active job count and notify idle if done
                if (m_activeJobs.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                    std::lock_guard<std::mutex> lock(m_queueMutex);
                    m_idleCv.notify_all();
                }
            }
        });
    }
}

JobDispatcher::~JobDispatcher() {
    m_stop.store(true, std::memory_order_release);
    m_cv.notify_all();

    for (std::thread& worker : m_workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void JobDispatcher::enqueue(std::function<void()> job) {
    m_activeJobs.fetch_add(1, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        m_tasks.push(std::move(job));
    }
    m_cv.notify_one();
}

void JobDispatcher::waitIdle() {
    std::unique_lock<std::mutex> lock(m_queueMutex);
    m_idleCv.wait(lock, [this]() {
        return m_activeJobs.load(std::memory_order_acquire) == 0;
    });
}

JobDispatcher& JobDispatcher::getInstance() {
    static JobDispatcher s_instance;
    return s_instance;
}

} // namespace Luma::CRXSH::Jobs
