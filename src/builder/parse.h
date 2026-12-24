/**************************************************************/
/* ********************************************************** */
/* *                                                        * */
/* *  Copyright (C) 2001-2011                               * */
/* *  Boris Konev                                           * */
/* *  The University of Liverpool                           * */
/* *                                                        * */
/* *  This program is free software; you can redistribute   * */
/* *  it and/or modify it under the terms of the GNU        * */
/* *  General Public License as published by the Free       * */
/* *  Software Foundation; either version 2 of the License, * */
/* *  or (at your option) any later version.                * */
/* *                                                        * */
/* *  This program is distributed in the hope that it will  * */
/* *  be useful, but WITHOUT ANY WARRANTY; without even     * */
/* *  the implied warranty of MERCHANTABILITY or FITNESS    * */
/* *  FOR A PARTICULAR PURPOSE.  See the GNU General Public * */
/* *  License for more details.                             * */
/* *                                                        * */
/* *  You should have received a copy of the GNU General    * */
/* *  Public License along with this program; if not, write * */
/* *  to the Free Software Foundation, Inc., 59 Temple      * */
/* *  Place, Suite 330, Boston, MA  02111-1307  USA         * */
/* *                                                        * */
/* *                                                        * */
/* ********************************************************** */
/**************************************************************/
#ifndef __PARSE_H__
#define __PARSE_H__

#include <stdio.h>
#include <string>
#include <cstring>
#include <cerrno>
#include "generic_builder.h"
#include "ordering.h"

extern int trp_yyparse(void *);
extern FILE *trp_yyin;
extern FILE *trp_yyinsave;
extern bool orderFileGiven;
extern int trp_errlineno;
extern bool trp_order_seen;
extern void trp_restart_scanner(FILE*);

extern Builders::pbuilding_obj trp_parse_result;

namespace Exceptions
{
    class ParserException : public Exception
    {
    public:
        virtual void
        module(std::ostream& os) const
        {
            os << "Parser";
        };
    }; // class BuilderException
    class FileError : public ParserException
    {
    private:
        std::string name;
    public:
        FileError(std::string n)
        : name(n)
        { }
        virtual void
        what (std::ostream& os) const
        {
            os << name << std::endl ; 
        }
    }; // class ParserFailure

    class ParserFailure : public ParserException
    {
    private:
        std::string name;
    public:
        ParserFailure(std::string n)
        : name(n)
        { }
        virtual void
        what (std::ostream& os) const
        {
            os << "Parser failed with " << name << std::endl ; 
        }
    }; // class ParserFailure

    // The whole input has been read, and one of its initial clauses is empty
    class EmptyClauseInInput : public ParserException
    {
    public:
        EmptyClauseInInput() {}
        virtual void what (std::ostream& os) const
        {
            os << "Empty clause in the input\n";
        }
    };
} // namespace Exceptions

namespace Parsers
{
    using namespace Exceptions;

    template<typename _ConcreteBuilder>
    class TRPParser
    {
    public:
        // Parses SNF clauses. The text is not changed, though it is not
        // const. The ordering is used if there is no order file and the
        // text does not begin with order(...).
        TRPParser(std::string& text, const std::string& orderFileName, Ordering ordering);

        bool
        parseOk() const
        {
            return myParseOk;
        }

        // to be called once: the parser does not keep the clause set
        typename _ConcreteBuilder::ClauseSet
        getClauseSet() const;
        
    private:
        // Closes the input files of the parse (the order file, if it is
        // still open, and the main file) and resets the scanner state.
        static void
        closeInputFiles()
        {
            if (trp_yyin && trp_yyin != trp_yyinsave)
            {
                fclose(trp_yyin);
            }
            if (trp_yyinsave)
            {
                fclose(trp_yyinsave);
            }
            trp_yyin = 0;
            trp_yyinsave = 0;
            orderFileGiven = false;
        }

        void
        parse(FILE* input, const std::string& orderFileName);

        bool myParseOk;
        Builders::pbuilding_obj myBuildingObj;
        _ConcreteBuilder myBuilder;
    };

    template<typename _ConcreteBuilder> 
        TRPParser<_ConcreteBuilder>::TRPParser(std::string& text,
                const std::string& orderFileName, Ordering ordering)
        : myParseOk(false), myBuildingObj(0)
        {
            const auto open = [&text]()
            {
                // (a file in memory may not be empty)
                static char nothing[] = " ";
                FILE* input = text.empty() ? fmemopen(nothing, 1, "r")
                    : fmemopen(&text[0], text.size(), "r");
                if (!input)
                {
                    throw FileError("Cannot read the clauses from memory");
                }
                return input;
            };
            trp_order_seen = false;
            if (ordering != Ordering::input && orderFileName.empty())
            {
                // The numbers of the propositions are given in the order in
                // which the builder sees them, so first read the text
                // without it
                Builders::OrderingBuilder occurrences;
                orderFileGiven = false;
                trp_yyinsave = open();
                trp_restart_scanner(trp_yyinsave);
                const bool good = !trp_yyparse(&occurrences);
                closeInputFiles();
                if (!good)
                {
                    return; // the error has been reported
                }
                if (!trp_order_seen)
                {
                    for (const std::string& name : occurrences.getOrder(ordering))
                    {
                        myBuilder.build_atom(name.c_str());
                    }
                }
            }
            parse(open(), orderFileName);
        }

    template<typename _ConcreteBuilder> 
        void
        TRPParser<_ConcreteBuilder>::parse(FILE* input, const std::string& orderFileName)
        {
            trp_yyinsave = input;
            if(orderFileName != "")
            {
                orderFileGiven = true;
                trp_yyin = fopen(orderFileName.c_str(),"r");
                if (!trp_yyin)
                {
                    fclose(trp_yyinsave);
                    trp_yyinsave = 0;
                    orderFileGiven = false;
                    std::string error = "Cannot open order file \"" + orderFileName + "\"\n" + 
                        std::strerror(errno);
                    throw FileError(error);
                }
            }
            else
            {
                orderFileGiven = false;
                trp_yyin = trp_yyinsave;
            }
            trp_restart_scanner(trp_yyin);

            try
            {
                myParseOk = !(trp_yyparse(&myBuilder));
            }
            catch (...)
            {
                closeInputFiles();
                throw;
            }
            closeInputFiles();
            if (myParseOk && myBuilder.isEmptyInitialClause())
            {
                throw EmptyClauseInInput();
            }
            myBuildingObj = trp_parse_result;
        }

    template<typename _ConcreteBuilder>
        typename _ConcreteBuilder::ClauseSet
        TRPParser<_ConcreteBuilder>::getClauseSet() const
        {
            if(parseOk())
            {
                return _ConcreteBuilder::getClauseSet(myBuildingObj);
            }
            else
            {
                throw ParserFailure("Attempt to get the clause set when parser failed\n");
            }
        }
} // namespace Parsers

#endif // __PARSE_H__
