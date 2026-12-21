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
#include "options.h"
#include <cctype>
#include <sstream>
#include "config.h"
#include "modules.h"
#include "misc/tracer.h"

TRPPPOptions::TRPPPOptions(int argc, char** argv)
{
    gengetopt_args_info args_info; 

    if(cmdline_parser(argc, argv, &args_info) != 0)
    {
        reportFailure("Failed to parse the command line\n");
    }

    if(args_info.inputs_num != 1)
    {
        reportFailure("");
    }

    myFileName = args_info.inputs[0];

    if(args_info.snf_flag + args_info.ltl_flag + args_info.auto_flag > 1)
    {
        reportFailure("Give at most one of --snf, --ltl and --auto\n");
    }
    myInputFormat = args_info.snf_flag ? InputFormat::snf
        : (args_info.ltl_flag ? InputFormat::ltl : InputFormat::automatic);
    myLtlSyntax = LtlSyntax::trp;
    if(args_info.ltl_syntax_given)
    {
        const std::string s = args_info.ltl_syntax_arg;
        if(s == "spot")
            myLtlSyntax = LtlSyntax::spot;
        else if(s == "nusmv")
            myLtlSyntax = LtlSyntax::nusmv;
        else if(s != "trp")
            reportFailure("--ltl-syntax must be trp, spot or nusmv\n");
    }
    myLtlLegacy = args_info.ltl_legacy_flag;

    myShowInput  = args_info.show_input_flag;
    myShowResult = args_info.show_result_flag;
    myQuiet      = args_info.quiet_flag;

    if(myQuiet)
    {
        if (myShowInput || myShowResult)
        {
            reportFailure("Incompatible options\n");
        }
        else
        {
            myShowInput = false;
            myShowResult = false;
        }
    }

    if(args_info.select_by_given)
    {
        if(std::string("DFS") == args_info.select_by_arg)
        {
            myDFS = true;
        }
        else 
            if(std::string("BFS") == args_info.select_by_arg)
            {
                myDFS = false;
            }
            else
            {
                reportFailure(std::string("Illegal value for the \"select-by\" option: ")+ args_info.select_by_arg);
            }
    }
    else
    {
        myDFS = true; // default value
    }

    myUsePretest = args_info.pretest_flag;

    myUseFSR = args_info.FSR_flag;

    myProfile = args_info.profile_flag;

    myLoopConclusion = LoopConclusion::single;
    if(args_info.loop_conclusion_given)
    {
        const std::string value(args_info.loop_conclusion_arg);
        if(value == "pair")
        {
            myLoopConclusion = LoopConclusion::pair;
        }
        else if(value == "single")
        {
            myLoopConclusion = LoopConclusion::single;
        }
        else if(value == "both")
        {
            myLoopConclusion = LoopConclusion::both;
        }
        else if(value == "dfk")
        {
            myLoopConclusion = LoopConclusion::dfk;
        }
        else
        {
            reportFailure("Illegal value for the \"loop-conclusion\" option: " + value + "\n");
        }
    }

    myTimeLimit = 0;
    if(args_info.time_limit_given)
    {
        if(args_info.time_limit_arg <= 0)
        {
            reportFailure("The time limit must be a positive number of seconds\n");
        }
        myTimeLimit = static_cast<unsigned int>(args_info.time_limit_arg);
    }

    if(args_info.order_given)
    {
        myOrderFile = args_info.order_arg;
    }
    else 
    {
        myOrderFile = "";
    }
#ifdef USE_TRACING
    if(args_info.trace_given)
    {
        std::string argString(args_info.trace_arg);
        // Module names may be separated by whitespace or punctuation,
        // e.g. "-ttempres,loopsearch" (as with the Boost tokenizer
        // used before).
        for (std::string::iterator c = argString.begin();
                c != argString.end(); ++c)
        {
            if (std::ispunct(static_cast<unsigned char>(*c)))
            {
                *c = ' ';
            }
        }
        std::istringstream iss(argString);
        std::string token;
        while (iss >> token)
        {
            if(token == "index")
            {
                setTrace(indexModule);
            }
            else
                if(token == "tempres")
                {
                    setTrace(tempresModule);
                }
                else
                    if(token == "loopsearch")
                    {
                        setTrace(loopsearchModule);
                    }
                    else
                        if(token == "resolution")
                        {
                            setTrace(resolutionModule);
                        }
                        else
                            if(token == "subsumption")
                            {
                                setTrace(subsumptionModule);
                            }
                            else
                                if(token == "forward")
                                {
                                    setTrace(forwardsubsumptionModule);
                                }
                                else
                                    if(token == "backward")
                                    {
                                        setTrace(backwardsubsumptionModule);
                                    }
                                    else 
                                        if(token == "pretest")
                                        {
                                            setTrace(pretestModule);
                                        }
                                        else
                                            if(token == "FSR")
                                            {
                                                setTrace(FSRModule);
                                            } 
                                            else 
                                            {
                                                reportFailure(std::string("Tracing of ") + token + " unsupported");
                                            }
        }
    }
#endif
}

void
TRPPPOptions::reportFailure(std::string s )
{
    cmdline_parser_print_help();
    throw Exceptions::WrongOption(std::string("\n") + s);
}
