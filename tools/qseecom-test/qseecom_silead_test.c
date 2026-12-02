// SPDX-License-Identifier: GPL-2.0-only
/*
 * qseecom-silead-test — load the signed sileadta trustlet from the modem
 * firmware partition (already assembled into sileadta.img) and send one
 * command through the mainline QSEECOM SCM interface.
 *
 * This is a bring-up probe: it proves whether qcom_scm_qseecom_app_load()
 * can start the vendor TA without Android's QSEECom driver.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/kernel_read_file.h>
#include <linux/vmalloc.h>
#include <linux/slab.h>

#include <linux/firmware/qcom/qcom_scm.h>
#include <linux/firmware/qcom/qcom_tzmem.h>

#define TA_PATH "/lib/firmware/qcom/sm6225/sileadta.img"

static int __init qsee_test_init(void)
{
	struct qcom_tzmem_pool_config cfg = {
		.initial_size = SZ_2M,
		.policy = QCOM_TZMEM_POLICY_ON_DEMAND,
		.increment = SZ_2M,
		.max_size = SZ_8M,
	};
	struct qcom_tzmem_pool *pool;
	void *img = NULL, *tzimg, *req, *rsp;
	size_t isz = 0, n;
	u32 app_id = 0, *r;
	int ret;

	pool = qcom_tzmem_pool_new(&cfg);
	if (IS_ERR_OR_NULL(pool)) {
		pr_err("qsee-test: tzmem pool failed: %ld\n", PTR_ERR(pool));
		return -ENOMEM;
	}

	ret = kernel_read_file_from_path(TA_PATH, 0, &img, SZ_4M, &isz,
					 READING_FIRMWARE);
	if (ret < 0) {
		pr_err("qsee-test: read %s: %d\n", TA_PATH, ret);
		goto out_pool;
	}
	n = isz;
	pr_info("qsee-test: image %zu bytes\n", n);

	tzimg = qcom_tzmem_alloc(pool, n, GFP_KERNEL);
	if (!tzimg) {
		ret = -ENOMEM;
		goto out_img;
	}
	memcpy(tzimg, img, n);

	ret = qcom_scm_qseecom_app_load(tzimg, n, &app_id);
	pr_info("qsee-test: app_load ret=%d app_id=%u\n", ret, app_id);
	qcom_tzmem_free(tzimg);
	if (ret < 0)
		goto out_img;

	req = qcom_tzmem_alloc(pool, 64, GFP_KERNEL);
	rsp = qcom_tzmem_alloc(pool, 64, GFP_KERNEL);
	if (!req || !rsp) {
		ret = -ENOMEM;
	} else {
		memset(req, 0, 64);
		memset(rsp, 0, 64);
		*(u32 *)req = 0x50;	/* GET_VERSIONS */
		ret = qcom_scm_qseecom_app_send(app_id, req, 64, rsp, 64);
		r = rsp;
		pr_info("qsee-test: send 0x50 ret=%d rsp=%08x %08x %08x %08x %08x %08x\n",
			ret, r[0], r[1], r[2], r[3], r[4], r[5]);
	}
	if (req)
		qcom_tzmem_free(req);
	if (rsp)
		qcom_tzmem_free(rsp);

out_img:
	vfree(img);
out_pool:
	qcom_tzmem_pool_free(pool);
	return 0;
}

static void __exit qsee_test_exit(void) {}

module_init(qsee_test_init);
module_exit(qsee_test_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("sileadta QSEECOM load probe");
