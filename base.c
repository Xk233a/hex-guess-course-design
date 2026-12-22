#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <ctype.h>

// 任务1：猜0-9的数字
void guessSingleNumber() {
    int secret, guess;
    secret = rand() % 10; // 产生0-9的随机数
    
    printf("\n--- 任务1：猜数字 (0-9) ---\n");
    while (1) {
        printf("请输入你的猜测: ");
        scanf("%d", &guess);
        
        if (guess == secret) {
            printf("恭喜你，猜对了！\n");
            break;
        } else if (guess > secret) {
            printf("太大了！\n");
        } else {
            printf("太小了！\n");
        }
    }
}

// 任务2和3：猜三位不重叠的十六进制数
void guessHexNumber() {
    char secret[4];
    char guess[10];
    int i, j, attempts = 0;
    int maxAttempts = 8;
    int isDuplicate;
    char temp;

    // 1. 生成三位不重叠的十六进制数
    srand(time(NULL)); // 初始化随机数种子
    for (i = 0; i < 3; i++) {
        while (1) {
            // 生成0-15的随机数，转换为对应的字符
            int val = rand() % 16;
            if (val < 10) {
                secret[i] = '0' + val;
            } else {
                secret[i] = 'A' + (val - 10);
            }
            
            // 检查是否与前面生成的字符重复
            isDuplicate = 0;
            for (j = 0; j < i; j++) {
                if (secret[i] == secret[j]) {
                    isDuplicate = 1;
                    break;
                }
            }
            if (!isDuplicate) break; // 不重复则跳出，生成下一位
        }
    }
    secret[3] = '\0'; // 字符串结束符

    // 2. 猜数字与评分逻辑
    printf("\n--- 任务2&3：猜三位十六进制数 ---\n");
    printf("提示：请输入3位十六进制数(0-9, A-F)，字母不分大小写。\n");
    
    while (attempts < maxAttempts) {
        printf("\n第 %d 次猜测 (剩余 %d 次): ", attempts + 1, maxAttempts - attempts);
        scanf("%s", guess);
        
        // 将用户输入的字母统一转为大写，方便比较
        for (i = 0; guess[i] != '\0'; i++) {
            guess[i] = toupper(guess[i]);
        }
        
        // 计算完全匹配的数量（数字和位置都对）
        int exactMatches = 0;
        for (i = 0; i < 3; i++) {
            if (guess[i] == secret[i]) {
                exactMatches++;
            }
        }
        
        if (exactMatches == 3) {
            // 猜对了！计算评分
            // 评分规则：基础分100分，每多猜一次扣10分
            int score = 100 - (attempts * 10);
            printf("\n🎉 恭喜你，完全猜对了！正确答案是: %s\n", secret);
            printf("🏆 你的得分是: %d 分\n", score);
            return; // 猜对后直接结束该游戏
        } else {
            // 猜错了，给出提示
            printf("❌ 猜错了！你有 %d 个数字位置和值都猜对了。\n", exactMatches);
            attempts++;
        }
    }
    
    // 8次都没猜对
    printf("\n💥 游戏失败！你已经用尽了 %d 次机会。\n", maxAttempts);
    printf("正确答案是: %s\n", secret);
}

int main() {
    // 设置随机数种子（针对任务1）
    srand(time(NULL));
    int choice;

    while (1) {
        printf("\n========== 猜数字游戏菜单 ==========\n");
        printf("1. 玩猜数字游戏 (0-9)\n");
        printf("2. 玩猜三位十六进制数游戏 (8次机会)\n");
        printf("3. 退出游戏\n");
        printf("请选择 (1-3): ");
        scanf("%d", &choice);

        if (choice == 1) {
            guessSingleNumber();
        } else if (choice == 2) {
            guessHexNumber();
        } else if (choice == 3) {
            printf("感谢游玩，再见！\n");
            break;
        } else {
            printf("输入无效，请重新输入！\n");
        }
    }
    return 0;
}