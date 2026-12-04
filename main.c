#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
#include <netinet/in.h>
#include <string.h>
#include <signal.h>


static volatile sig_atomic_t running = 1;

void handle_sigint(int sig) {
    (void)sig;
    running = 0;
}


int main(void){

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler= handle_sigint;
    sigaction(SIGINT, &sa, NULL);


    printf("Hello World!\n");
    //Creating the socket
    int fd= socket(AF_INET,SOCK_STREAM, 0);

    if(fd==-1){
        perror("The socket can not be created.");

        return 1;
    }


    int on=1; 

    printf("socket fd = %d\n", fd);
    //Changeing the settings
    int setting = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));

    if(setting==-1){
        perror("Failed to change the setting");
        close(fd);
        return 1;
    }

    //adress label for your server
    struct sockaddr_in addr;

    //sets the adress labels's values to 0
    memset(&addr, 0, sizeof(addr));

    addr.sin_family=AF_INET;
    addr.sin_port=htons(1883);
    addr.sin_addr.s_addr=INADDR_ANY;

    // Puts addr label on the fs socket
    int label=bind(fd, (struct sockaddr *)&addr, sizeof(addr));
    
    if(label==-1){
        perror("Failed to label the socket");
        close(fd);
        return 1;
    }

    // makes the server listen for clients
    int listening = listen(fd,10);

    if(listening==-1){
        perror("Failed to start letting clients connect to this socket");
        close(fd);
        return 1;
    }

    
    while(running == 1){
    //accept clients 
    int client_fd = accept(fd,NULL,NULL);

    if(running==0&&client_fd==-1){
        break;
    }

    if(client_fd == -1){
        perror("Failed to accept the new client");
        close(fd);
        return 1;
    }
    
    printf("client fd = %d\n", client_fd);

    while(1){

    // reads what client has sent you smd prints it
    unsigned char buf[1024];
    ssize_t n= read(client_fd, buf, sizeof(buf));// returns how many bytes it read
    if(n==-1){
        perror("Failed to read from the cleint");

        break;
    }

    if(n==0){
        printf("Client disconnected\n");

        break;
    }else{
        // hex print
        for(int i=0; i<n; i++){
            printf("%02x ", buf[i]);
        }
         printf("\n");

         // type print
         int type= buf[0]>>4;
         printf("Type=%d\n", type);

         //lenght print
         int length = 0;
         int start = 0;
         int multiplier = 1;
         
         for(int i=1; i<5; i++){
         
            length = length + ( (buf[i]&0x7F) * multiplier);

            multiplier = multiplier * 128;

            if( (buf[i] & 0x80)==0){
                start=i+1;
                break;
            }
        }

        if(start==0){

            printf("Invalid Lenght\n");
            break;
        }

        printf("Lenght=%d\n",length);

        if(type==1){

        if(memcmp(&buf[start+2], "MQTT", 4) == 0){

            printf("Protocol is MQTT\n");

        }else{

            printf("Protocol is not MQTT\n");
            break;

        }

        // What version the broker is
        int level = buf[start+6];

        printf("Level=%d\n",level);

        //How much a client can stay allive with out saying anything
        int keepalive = buf[start+8] * 256 + buf[start+9];

        printf("Keep Alive=%d\n",keepalive);

        // The length of name of the client
        int id_length = buf[start+10] * 256 + buf[start+11];

        printf("ID length=%d\n",id_length);

        if(start+12+id_length > n){
            printf("Invalid ID length.\n");
            break;
        }

        //Name of the clent
        for( int i=0; i<id_length ; i++){

            printf("%c", buf[start+12+i]);

        }

        printf("\n");
    
        unsigned char connack[4] = {0x20, 0x02, 0x00, 0x00};
        

        write(client_fd, connack, sizeof(connack));
    }


     }
    }
 close(client_fd);

}

    
    close(fd);
    return 0;


}