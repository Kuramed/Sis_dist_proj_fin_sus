# Sis_dist_proj_fin_sus
Uma tentativa de criar algo parecido com o sistema do SUS..

gcc -Wall -Wextra estado_es_socket.c -o estado_es_socket -pthread -lrt
./estado_es_socket  9000

gcc -Wall -Wextra federacao_es_menu.c -o federacao_es_menu
./federacao_es_menu 127.0.0.1 9000

