#include <stdio.h>
#include "parser.h"

int main(void){
    int start = 0;
    int failed = 0;

    // Test 1: short length
    unsigned char test1[2] = {0x10, 0x0c};

    if(parse_length(test1, 2, &start) == 12){
        printf("Test 1 passed\n");
    }else{
        printf("Test 1 FAILED\n");
        failed++;
    }

    // Test 2: long length
    unsigned char test2[3] = {0x10 , 0xc8, 0x01};

    if(parse_length(test2, 3, &start) == 200){
        printf("Test 2 passed\n");
    }else{
        printf("Test 2 FAILED\n");
        failed++;
    }

     // Test 3: broken length
    unsigned char test3[5] = {0x10 , 0xff, 0xff, 0xff, 0xff};

    if(parse_length(test3, 5, &start) == -1){
        printf("Test 3 passed\n");
    }else{
        printf("Test 3 FAILED\n");
        failed++;
    }


    // Test 4: good CONNECT
    unsigned char test4[14] = {0x10, 0x0c, 0x00, 0x04, 0x4d, 0x51, 0x54, 0x54, 0x04, 0x02, 0x00, 0x3c, 0x00, 0x00};

    if(check_connect(test4, 14, 2) == 0){
        printf("Test 4 passed\n");
    }else{
        printf("Test 4 FAILED\n");
        failed++;
    }

    // Test 5: wrong CONNECT
    unsigned char test5[14] = {0x10, 0x0c, 0x00, 0x04, 0x50, 0x49, 0x5a, 0x5a, 0x04, 0x02, 0x00, 0x3c, 0x00, 0x00};

    if(check_connect(test5, 14, 2) == -1){
        printf("Test 5 passed\n");
    }else{
        printf("Test 5 FAILED\n");
        failed++;
    }

        // Test 6: good CONNECT
    unsigned char test6[14] = {0x10, 0x0c, 0x00, 0x04, 0x4d, 0x51, 0x54, 0x54, 0x04, 0x02, 0x00, 0x3c, 0xff, 0xff};

    if(check_connect(test6, 14, 2) == -2){
        printf("Test 6 passed\n");
    }else{
        printf("Test 6 FAILED\n");
        failed++;
    }



    return failed == 0 ? 0 : 1;
}