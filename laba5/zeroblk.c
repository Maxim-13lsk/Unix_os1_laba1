#include <linux/module.h>
#include <linux/init.h>
#include <linux/blkdev.h>
#include <linux/bio.h>
#include <linux/highmem.h>
#include <linux/version.h>

#define DEV_NAME "zeroblk"

static unsigned int size_mb = 1024;
module_param(size_mb, uint, 0444);
MODULE_PARM_DESC(size_mb, "Размер устройства в МиБ (по умолчанию 1024)");

static int major;
static struct gendisk *disk;

static void zeroblk_handle_bio(struct bio *bio)
{
	struct bio_vec bvec;
	struct bvec_iter iter;

	if (bio_op(bio) != REQ_OP_READ) {
		bio_io_error(bio);
		return;
	}

	bio_for_each_segment(bvec, bio, iter)
		memzero_page(bvec.bv_page, bvec.bv_offset, bvec.bv_len);

	bio_endio(bio);
}

#if LINUX_VERSION_CODE < KERNEL_VERSION(5, 16, 0)
static blk_qc_t zeroblk_submit_bio(struct bio *bio)
{
	zeroblk_handle_bio(bio);
	return BLK_QC_T_NONE;
}
#else
static void zeroblk_submit_bio(struct bio *bio)
{
	zeroblk_handle_bio(bio);
}
#endif

static const struct block_device_operations zeroblk_fops = {
	.owner      = THIS_MODULE,
	.submit_bio = zeroblk_submit_bio,
};

static struct gendisk *zeroblk_alloc_disk(void)
{
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 9, 0)
	struct queue_limits lim = { };
	struct gendisk *d = blk_alloc_disk(&lim, NUMA_NO_NODE);

	return IS_ERR(d) ? NULL : d;
#else
	return blk_alloc_disk(NUMA_NO_NODE);
#endif
}

static void zeroblk_free_disk(struct gendisk *d)
{
#if LINUX_VERSION_CODE < KERNEL_VERSION(6, 0, 0)
	blk_cleanup_disk(d);
#else
	put_disk(d);
#endif
}

static int __init zeroblk_init(void)
{
	int err;

	if (size_mb == 0) {
		pr_err(DEV_NAME ": size_mb должен быть больше 0\n");
		return -EINVAL;
	}

	major = register_blkdev(0, DEV_NAME);
	if (major < 0) {
		pr_err(DEV_NAME ": не удалось получить major-номер\n");
		return major;
	}

	disk = zeroblk_alloc_disk();
	if (!disk) {
		err = -ENOMEM;
		goto out_unregister;
	}

	disk->major = major;
	disk->first_minor = 0;
	disk->minors = 1;
	disk->fops = &zeroblk_fops;
	strscpy(disk->disk_name, DEV_NAME, DISK_NAME_LEN);

#if LINUX_VERSION_CODE >= KERNEL_VERSION(5, 17, 0)
	disk->flags |= GENHD_FL_NO_PART;
#else
	disk->flags |= GENHD_FL_NO_PART_SCAN;
#endif

	/* Ёмкость задаётся в секторах по 512 байт: 1 МиБ = 2048 секторов */
	set_capacity(disk, (sector_t)size_mb * 2048);
	set_disk_ro(disk, true);

	err = add_disk(disk);
	if (err)
		goto out_free;

	pr_info(DEV_NAME ": загружен, /dev/%s, major=%d, размер %u МиБ\n",
		DEV_NAME, major, size_mb);
	return 0;

out_free:
	zeroblk_free_disk(disk);
out_unregister:
	unregister_blkdev(major, DEV_NAME);
	return err;
}

static void __exit zeroblk_exit(void)
{
	del_gendisk(disk);
	zeroblk_free_disk(disk);
	unregister_blkdev(major, DEV_NAME);
	pr_info(DEV_NAME ": выгружен\n");
}

module_init(zeroblk_init);
module_exit(zeroblk_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Блочное устройство - имитатор /dev/zero");
