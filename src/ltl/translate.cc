/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  LTL to SNF translation                                * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#include <cctype>
#include <exception>
#include <functional>
#include <pthread.h>
#include <streambuf>
#include "ltl/simplify.h"
#include "ltl/snf.h"
#include "ltl/translate.h"

namespace Ltl
{
    namespace
    {
        // The translation recurses once per nesting level of the formula,
        // and long chains are deeply nested: run it on a thread with a
        // large stack (the memory is only reserved, not used).
        const size_t stackSize = static_cast<size_t>(1) << 30;

        struct Job
        {
            std::function<void()> work;
            std::exception_ptr error;
        };

        void*
        runJob(void* p)
        {
            Job* job = static_cast<Job*>(p);
            try
            {
                job->work();
            }
            catch (...)
            {
                job->error = std::current_exception();
            }
            return nullptr;
        }

        void
        runWithLargeStack(const std::function<void()>& work)
        {
            Job job;
            job.work = work;
            pthread_attr_t attributes;
            pthread_attr_init(&attributes);
            pthread_attr_setstacksize(&attributes, stackSize);
            pthread_t thread;
            const int failed = pthread_create(&thread, &attributes, runJob, &job);
            pthread_attr_destroy(&attributes);
            if (failed)
                work();   // no thread: try on this one
            else
                pthread_join(thread, nullptr);
            if (job.error)
                std::rethrow_exception(job.error);
        }

        // a stream buffer that appends to a string
        class StringBuffer : public std::streambuf
        {
        public:
            explicit StringBuffer(std::string& s) : myString(s) { }

        protected:
            int_type
            overflow(int_type c) override
            {
                if (c != traits_type::eof())
                    myString.push_back(traits_type::to_char_type(c));
                return traits_type::not_eof(c);
            }

            std::streamsize
            xsputn(const char* s, std::streamsize n) override
            {
                myString.append(s, static_cast<size_t>(n));
                return n;
            }

        private:
            std::string& myString;
        };
    } // namespace

    std::string
    translate(const std::string& formula, const Options& options)
    {
        std::string result;
        StringBuffer buffer(result);
        std::ostream out(&buffer);
        translate(formula, options, out);
        return result;
    }

    void
    translate(const std::string& formula, const Options& options, std::ostream& out)
    {
        runWithLargeStack([&]() {
            Store store;
            const Node* f = parse(formula, store, options.syntax);
            Normaliser normaliser(store);
            f = normaliser.nnf(f);
            if (options.simplify)
            {
                Simplifier simplifier(store, normaliser, options.fast);
                f = simplifier.simplify(f);
            }
            Clauses clauses;
            {
                SnfTranslator translator(store, options.renaming, options.improvements);
                clauses = translator.translate(f);
            }   // (its tables are freed before printing)
            printSnf(clauses, store, options.safeNames, out);
        });
    }

    bool
    looksLikeSnf(const std::string& text)
    {
        // skip spaces and comments (; to the end of the line)
        size_t i = 0;
        while (i < text.size())
        {
            if (std::isspace(static_cast<unsigned char>(text[i]))) ++i;
            else if (text[i] == ';' || text[i] == '%' || text[i] == '#')
                while (i < text.size() && text[i] != '\n') ++i;
            else break;
        }
        size_t j = i;
        while (j < text.size() && std::isalpha(static_cast<unsigned char>(text[j]))) ++j;
        const std::string word = text.substr(i, j - i);
        while (j < text.size() && std::isspace(static_cast<unsigned char>(text[j]))) ++j;
        // SNF files start with and([ or with an order(...) statement
        return (word == "and" || word == "order") && j < text.size() && text[j] == '(';
    }
} // namespace Ltl
