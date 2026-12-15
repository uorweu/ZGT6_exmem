void SystemInit(void) {}
void __libc_init_array(void) {}

void program(void);

int main(void)
{
    program();
    for (;;) {
    }
}
