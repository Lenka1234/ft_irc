/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   IrcParser.hpp                                      :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/13 16:24:47 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/13 16:27:19 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */

#ifndef IRCPARSER_HPP 
# define IRCPARSER_HPP 

# include <string> //store command/params as std::string.
# include <vector> //store parameters in std::vector.

struct IrcCommand //parsed IRC command line: COMMAND + params.
{
    std::string cmd; //command name (we’ll store it uppercase).
    std::vector<std::string> params; //parameters (including trailing param as last item).
};

class IrcParser // helper: no instances needed.
{
public:
    static IrcCommand parse(const std::string &line); //parse one IRC line (without "\r\n").
    static std::string toUpper(const std::string &s); //IRC commands are case-insensitive; we make sure they are upper case.
private:
    IrcParser();// Private ctor: no instantiation.
};

#endif