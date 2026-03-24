/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Channel.hpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: afajnoro <afajnoro@student.42prague.com    +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:44:06 by afajnoro          #+#    #+#             */
/*   Updated: 2026/03/18 08:15:43 by afajnoro         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */



#ifndef CHANNEL_HPP
# define CHANNEL_HPP

# include <string>  // for Channel names like "#general".
# include <map> // Membership list is a map (fd -> member info).
# include <set> //for invited nick list

struct ChannelMember // Info stored per member inside a channel.
{
    bool is_operator; // True if this member is a channel operator.

    ChannelMember() // Default: not an operator.
        : is_operator(false)
    {
    }
};

struct Channel// One IRC channel.
{
    std::string name; // Channel name
    std::map<int, ChannelMember> members; // Map: client fd -> member info.

    //channel modes
    bool invite_only; //+i
    bool topic_op_only; //+t
    bool has_key; //+k enabled
    std::string key; //+k value
    int user_limit; //+l value, -1 = no limit
    std::string topic; //TOPIC text
    std::set<std::string> invited; //nicks invited

    // Default constructor.
    Channel() : invite_only(false), topic_op_only(false), has_key(false), user_limit(-1)
    {
    }

    // Constructor with name.
    Channel(const std::string& n)
        : name(n), invite_only(false), topic_op_only(false), has_key(false), user_limit(-1)
    {
    }
};

struct ModeContext
{
    std::size_t argi;
    char sign;
    char outSign;
    std::string outModes;
    std::vector<std::string> outArgs;

    ModeContext() : argi(2), sign(0), outSign(0) {}
};

enum ModeStepResult
{
    MODE_ERROR,
    MODE_CONTINUE,
    MODE_APPLY
};

#endif
