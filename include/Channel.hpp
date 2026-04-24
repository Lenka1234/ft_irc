/* ************************************************************************** */
/*                                                                            */
/*                                                        :::      ::::::::   */
/*   Channel.hpp                                        :+:      :+:    :+:   */
/*                                                    +:+ +:+         +:+     */
/*   By: lhusarov <lhusarov@student.42.fr>          +#+  +:+       +#+        */
/*                                                +#+#+#+#+#+   +#+           */
/*   Created: 2026/03/04 19:44:06 by afajnoro          #+#    #+#             */
/*   Updated: 2026/04/20 12:11:58 by lhusarov         ###   ########.fr       */
/*                                                                            */
/* ************************************************************************** */



#ifndef CHANNEL_HPP
# define CHANNEL_HPP

# include <string>
# include <map>
# include <set>

struct ChannelMember
{
    bool is_operator;

    ChannelMember()
        : is_operator(false)
    {
    }
};

struct Channel
{
    std::string name;
    std::map<int, ChannelMember> members;

    bool invite_only;
    bool topic_op_only;
    bool has_key;
    std::string key;
    int user_limit;
    std::string topic;
    std::set<std::string> invited;

    Channel() : invite_only(false), topic_op_only(false), has_key(false), user_limit(-1)
    {
    }

    Channel(const std::string& n)
        : name(n), invite_only(false), topic_op_only(false), has_key(false), user_limit(-1)
    {
    }
};

#endif
