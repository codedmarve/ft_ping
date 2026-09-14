#include "ft_ping.h"


short int parser(int argc, char **argv, input_data *data)
{

	int	status;

	data->ttl = 0;
	data->c_flag = false;
	for (int i = 1; i < argc; i++)
	{
		if (argv[i][0] == '-')
		{
			if (strcmp(&argv[i][1], "c") == 0)
			{
				if (all_digits(argv[i + 1]) == 0) {
	
					data->c = atoi(argv[i + 1]);
					data->c_flag = true;
					i++;
					// todo error checks
				}
				// else
					// todo (also handle if 0 or empty string)
			}
			else if (strncmp(&argv[i][1], "-ttl=", 5) == 0)
			{
				if (all_digits(&argv[i][6]) == 0) {
					data->ttl = atoi(&argv[i][6]);
					if (data->ttl < 1)
					{
						if (data->ttl == 0)
							printf("%s: option value too small: 0\n", argv[0]);
						else if (data->ttl < 0)
							printf("%s: option value too big: %d\n", argv[0], data->ttl);
						return (1);
					}
					// else if
					// printf("ttl = %d\n", data->ttl);
				}
			}
			else
			{
				fprintf(stderr, "Error: parsing error\n");
				return 1;
			}
		}
		else
		{
			init_hints(&data->hints);
			status = getaddrinfo(argv[i], NULL, &data->hints, &data->result);
			if (status != 0) {
				fprintf(stderr, "%s: unknown host\n", argv[0]);
				return 1;
			}
			data->addr = argv[i];
		}
		
	}
	return 0;
}