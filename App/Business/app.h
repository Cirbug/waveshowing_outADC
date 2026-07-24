#ifndef APP_H              /* 防止头文件被重复包含。 */
#define APP_H              /* 定义业务模块头文件保护宏。 */

#ifdef __cplusplus         /* 使用 C++ 编译器时关闭函数名改编。 */
extern "C" {
#endif

void App_Init(void);       /* FreeRTOS 任务启动后调用一次。 */
void App_TaskStep(void);   /* 主任务循环中约每 1 ms 调用一次。 */

#ifdef __cplusplus         /* 结束 C 链接声明区域。 */
}
#endif

#endif /* APP_H：结束头文件保护。 */
