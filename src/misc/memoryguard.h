/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Memory limit of the searches that run next to the     * */
/* *  prover                                                * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __MEMORYGUARD_H__
#define __MEMORYGUARD_H__

#include <cstdlib>
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#endif

namespace TemporalProver
{
    // Whether the process has used so much memory that the searches that run
    // next to the prover (the lasso search, the counting thread), which are
    // optional, should give their part back. They share one address space
    // with it, and an allocation that fails ends all of them. So the measure
    // is the whole process: at most residentLimit bytes resident and, under
    // a limit on the address space (ulimit -v), at most half of that limit.
    class MemoryGuard
    {
    public:
        explicit MemoryGuard(unsigned long residentLimit)
        : myResidentLimit(residentLimit)
        {
            struct rlimit limit;
            if (getrlimit(RLIMIT_AS, &limit) == 0 && limit.rlim_cur != RLIM_INFINITY)
                myVirtualLimit = static_cast<unsigned long>(limit.rlim_cur / 2);
        }

        bool
        exceeded() const
        {
            unsigned long virtualSize = 0, resident = 0;
            measure(virtualSize, resident);
            return resident > myResidentLimit
                || (myVirtualLimit != 0 && virtualSize > myVirtualLimit);
        }

    private:
        unsigned long myResidentLimit;
        unsigned long myVirtualLimit = 0;   // 0: no limit

        // bytes; 0 if unknown
        static void
        measure(unsigned long& virtualSize, unsigned long& resident)
        {
#ifdef __APPLE__
            // the virtual size says nothing here (it includes the shared
            // cache), and the system does not enforce RLIMIT_AS
            mach_task_basic_info info;
            mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
            if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                        reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS)
                resident = static_cast<unsigned long>(info.resident_size);
            (void)virtualSize;
#else
            // no stdio: this must not allocate
            const int file = open("/proc/self/statm", O_RDONLY | O_CLOEXEC);
            if (file < 0)
                return;
            char text[128];
            const ssize_t n = read(file, text, sizeof(text) - 1);
            close(file);
            if (n <= 0)
                return;
            text[n] = 0;
            const unsigned long page = static_cast<unsigned long>(sysconf(_SC_PAGESIZE));
            char* end = text;
            virtualSize = std::strtoul(end, &end, 10) * page;
            resident = std::strtoul(end, &end, 10) * page;
#endif
        }
    };
} // namespace TemporalProver

#endif // __MEMORYGUARD_H__
