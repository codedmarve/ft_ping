NAME		=	ft_ping

CC			=	gcc
CFLAGS		=	-Wall -Wextra -Werror

SRCS		=	main.c parser.c utils.c packet.c reply.c
OBJS		=	$(SRCS:.c=.o)
HDRS		=	ft_ping.h

all:		$(NAME)

$(NAME):	$(OBJS)
			@$(CC) $(CFLAGS) $(OBJS) -o $(NAME) -lm
			@echo "$(NAME) created"

%.o:		%.c $(HDRS)
			@$(CC) $(CFLAGS) -c $< -o $@

clean:
			@rm -f $(OBJS)

fclean:		clean
			@rm -f $(NAME)

re:			fclean all

.PHONY:		all clean fclean re
