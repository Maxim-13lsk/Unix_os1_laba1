
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/workqueue.h>
#include <linux/slab.h>
#include <linux/delay.h>
#include <linux/random.h>

#define MIN_WORKS 3
#define MAX_WORKS 5

#define MIN_STAGES 2
#define MAX_STAGES 4

#define MIN_ACTIVE 1
#define MAX_ACTIVE 3

#define MIN_DELAY 1000
#define MAX_DELAY 2000

struct lab_work {
    struct work_struct work;
    unsigned int id;
    unsigned int stages;
    unsigned int completed;
    unsigned int delay;
};

static struct workqueue_struct *queue;

static struct lab_work *items[MAX_WORKS];

static unsigned int work_count;
static unsigned int max_active;

static void lab_work_handler(struct work_struct *work)
{
    struct lab_work *item;
    unsigned int stage;

    item = container_of(work, struct lab_work, work);

    pr_info("lab4: work %u started, stages=%u\n",
            item->id, item->stages);

    for (stage = 0; stage < item->stages; ++stage) {

        pr_info("lab4: work %u: stage %u/%u\n",
                item->id, stage + 1, item->stages);

        msleep(item->delay);

        item->completed = stage + 1;
    }

    pr_info("lab4: work %u finished (%u/%u stages)\n",
            item->id, item->completed, item->stages);
}

static int __init lab4_init(void)
{
    unsigned int i;
    unsigned int works;

    pr_info("lab4: module loading\n");

    work_count = 0;

    works = MIN_WORKS +
            (get_random_u32() % (MAX_WORKS - MIN_WORKS + 1));

    max_active = MIN_ACTIVE +
                 (get_random_u32() % (MAX_ACTIVE - MIN_ACTIVE + 1));

    pr_info("lab4: number of works = %u\n", works);
    pr_info("lab4: max_active = %u\n", max_active);

    queue = alloc_workqueue("lab4_queue", WQ_UNBOUND, max_active);

    if (!queue) {
        pr_err("lab4: cannot create workqueue\n");
        return -ENOMEM;
    }

    for (i = 0; i < works; ++i) {

        items[i] = kmalloc(sizeof(struct lab_work), GFP_KERNEL);

        if (!items[i]) {
            pr_err("lab4: memory allocation failed\n");
            goto error;
        }

        items[i]->id = i + 1;

        items[i]->stages = MIN_STAGES +
            (get_random_u32() % (MAX_STAGES - MIN_STAGES + 1));

        items[i]->delay = MIN_DELAY +
            (get_random_u32() % (MAX_DELAY - MIN_DELAY + 1));

        items[i]->completed = 0;

        INIT_WORK(&items[i]->work, lab_work_handler);

        work_count++;

        if (!queue_work(queue, &items[i]->work)) {
            pr_err("lab4: cannot queue work %u\n", i + 1);
            goto error;
        }

        pr_info("lab4: work %u added to queue\n", i + 1);
    }

    pr_info("lab4: all works added to queue\n");

    return 0;

error:
    flush_workqueue(queue);

    for (i = 0; i < work_count; ++i) {
        kfree(items[i]);
        items[i] = NULL;
    }

    work_count = 0;

    destroy_workqueue(queue);
    queue = NULL;

    return -ENOMEM;
}

static void __exit lab4_exit(void)
{
    unsigned int i;

    pr_info("lab4: module unloading\n");

    flush_workqueue(queue);

    pr_info("lab4: all works have finished\n");

    for (i = 0; i < work_count; ++i) {

        pr_info("lab4: work %u completed %u/%u stages\n",
                items[i]->id,
                items[i]->completed,
                items[i]->stages);

        kfree(items[i]);
        items[i] = NULL;
    }

    work_count = 0;

    destroy_workqueue(queue);
    queue = NULL;

    pr_info("lab4: all resources released\n");
    pr_info("lab4: module unloaded\n");
}

module_init(lab4_init);
module_exit(lab4_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Student");
MODULE_DESCRIPTION("TSU lab4: long works using workqueue");
