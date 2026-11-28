-- ==================================================
-- 模型：零售数据中台示例    作者：Data Model Management Tool
-- 目标数据库：Microsoft SQL Server    Schema：dw
-- ==================================================

-- 区域：贴源层（ODS）
IF OBJECT_ID(N'dw.ods_order', N'U') IS NOT NULL DROP TABLE dw.ods_order;

CREATE TABLE dw.ods_order (
  order_id BIGINT NOT NULL,
  customer_id BIGINT NOT NULL,
  product_id BIGINT NOT NULL,
  order_amt DECIMAL(18,2),
  order_time DATETIME2,
  source_sys NVARCHAR(32),
  CONSTRAINT pk_ods_order PRIMARY KEY (order_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'订单业务系统贴源表', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_order';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'订单唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_order', @level2type=N'COLUMN', @level2name=N'order_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_order', @level2type=N'COLUMN', @level2name=N'customer_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_order', @level2type=N'COLUMN', @level2name=N'product_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'订单成交金额', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_order', @level2type=N'COLUMN', @level2name=N'order_amt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'下单时间', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_order', @level2type=N'COLUMN', @level2name=N'order_time';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'来源业务系统', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_order', @level2type=N'COLUMN', @level2name=N'source_sys';

-- 分区字段: dt，建议基路径: /data/warehouse/ods/ods_order
CREATE UNIQUE INDEX pkidx_ods_order ON dw.ods_order (order_id);
IF OBJECT_ID(N'dw.ods_customer', N'U') IS NOT NULL DROP TABLE dw.ods_customer;

CREATE TABLE dw.ods_customer (
  customer_id BIGINT NOT NULL,
  customer_name NVARCHAR(128) NOT NULL,
  mobile NVARCHAR(32),
  city NVARCHAR(64),
  register_date DATE,
  CONSTRAINT pk_ods_customer PRIMARY KEY (customer_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户业务系统贴源表', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_customer';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_customer', @level2type=N'COLUMN', @level2name=N'customer_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户姓名', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_customer', @level2type=N'COLUMN', @level2name=N'customer_name';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'联系电话', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_customer', @level2type=N'COLUMN', @level2name=N'mobile';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'所在城市', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_customer', @level2type=N'COLUMN', @level2name=N'city';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户注册日期', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ods_customer', @level2type=N'COLUMN', @level2name=N'register_date';
CREATE UNIQUE INDEX pkidx_ods_customer ON dw.ods_customer (customer_id);

-- 区域：明细层（DWD）
IF OBJECT_ID(N'dw.dwd_customer', N'U') IS NOT NULL DROP TABLE dw.dwd_customer;

CREATE TABLE dw.dwd_customer (
  customer_id BIGINT NOT NULL,
  customer_name NVARCHAR(128) NOT NULL,
  customer_level NVARCHAR(16),
  city NVARCHAR(64),
  register_date DATE,
  CONSTRAINT pk_dwd_customer PRIMARY KEY (customer_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户维度明细数据', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_customer';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_customer', @level2type=N'COLUMN', @level2name=N'customer_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户姓名', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_customer', @level2type=N'COLUMN', @level2name=N'customer_name';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户等级', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_customer', @level2type=N'COLUMN', @level2name=N'customer_level';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'所在城市', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_customer', @level2type=N'COLUMN', @level2name=N'city';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户注册日期', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_customer', @level2type=N'COLUMN', @level2name=N'register_date';
CREATE UNIQUE INDEX pkidx_dwd_customer ON dw.dwd_customer (customer_id);
IF OBJECT_ID(N'dw.dwd_order', N'U') IS NOT NULL DROP TABLE dw.dwd_order;

CREATE TABLE dw.dwd_order (
  order_id BIGINT NOT NULL,
  customer_id BIGINT NOT NULL,
  product_id BIGINT NOT NULL,
  order_amt DECIMAL(18,2),
  discount_amt DECIMAL(18,2),
  order_time DATETIME2,
  CONSTRAINT pk_dwd_order PRIMARY KEY (order_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'订单交易明细事实', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'订单唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order', @level2type=N'COLUMN', @level2name=N'order_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'关联客户', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order', @level2type=N'COLUMN', @level2name=N'customer_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'关联商品', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order', @level2type=N'COLUMN', @level2name=N'product_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'订单成交金额', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order', @level2type=N'COLUMN', @level2name=N'order_amt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'优惠金额', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order', @level2type=N'COLUMN', @level2name=N'discount_amt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'下单时间', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order', @level2type=N'COLUMN', @level2name=N'order_time';
CREATE UNIQUE INDEX pkidx_dwd_order ON dw.dwd_order (order_id);
IF OBJECT_ID(N'dw.dwd_product', N'U') IS NOT NULL DROP TABLE dw.dwd_product;

CREATE TABLE dw.dwd_product (
  product_id BIGINT NOT NULL,
  product_name NVARCHAR(128) NOT NULL,
  category NVARCHAR(64),
  unit_price DECIMAL(18,2),
  CONSTRAINT pk_dwd_product PRIMARY KEY (product_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品维度明细数据', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_product';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_product', @level2type=N'COLUMN', @level2name=N'product_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品名称', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_product', @level2type=N'COLUMN', @level2name=N'product_name';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品分类', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_product', @level2type=N'COLUMN', @level2name=N'category';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品单价', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_product', @level2type=N'COLUMN', @level2name=N'unit_price';
CREATE UNIQUE INDEX pkidx_dwd_product ON dw.dwd_product (product_id);

-- 区域：汇总层（DWS）
IF OBJECT_ID(N'dw.dws_customer_sales', N'U') IS NOT NULL DROP TABLE dw.dws_customer_sales;

CREATE TABLE dw.dws_customer_sales (
  customer_id BIGINT NOT NULL,
  customer_name NVARCHAR(128) NOT NULL,
  order_cnt BIGINT,
  total_amt DECIMAL(18,2),
  avg_amt DECIMAL(18,2),
  last_order_date DATE,
  CONSTRAINT pk_dws_customer_sales PRIMARY KEY (customer_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'按客户粒度的销售汇总', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_customer_sales';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_customer_sales', @level2type=N'COLUMN', @level2name=N'customer_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户姓名', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_customer_sales', @level2type=N'COLUMN', @level2name=N'customer_name';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'累计订单数量', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_customer_sales', @level2type=N'COLUMN', @level2name=N'order_cnt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'累计销售金额', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_customer_sales', @level2type=N'COLUMN', @level2name=N'total_amt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'笔均销售金额', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_customer_sales', @level2type=N'COLUMN', @level2name=N'avg_amt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'最近一次下单日期', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_customer_sales', @level2type=N'COLUMN', @level2name=N'last_order_date';

-- 分区字段: dt，建议基路径: /data/warehouse/dws/dws_customer_sales
CREATE UNIQUE INDEX pkidx_dws_customer_sales ON dw.dws_customer_sales (customer_id);
IF OBJECT_ID(N'dw.dws_product_sales', N'U') IS NOT NULL DROP TABLE dw.dws_product_sales;

CREATE TABLE dw.dws_product_sales (
  product_id BIGINT NOT NULL,
  product_name NVARCHAR(128) NOT NULL,
  sale_qty BIGINT,
  sale_amt DECIMAL(18,2),
  stat_date DATE,
  CONSTRAINT pk_dws_product_sales PRIMARY KEY (product_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'按商品粒度的销售汇总', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_product_sales';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_product_sales', @level2type=N'COLUMN', @level2name=N'product_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品名称', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_product_sales', @level2type=N'COLUMN', @level2name=N'product_name';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'累计销售数量', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_product_sales', @level2type=N'COLUMN', @level2name=N'sale_qty';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'累计销售金额', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_product_sales', @level2type=N'COLUMN', @level2name=N'sale_amt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'统计业务日期', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dws_product_sales', @level2type=N'COLUMN', @level2name=N'stat_date';

-- 分区字段: dt，建议基路径: /data/warehouse/dws/dws_product_sales
CREATE UNIQUE INDEX pkidx_dws_product_sales ON dw.dws_product_sales (product_id);

-- 区域：应用层（ADS）
IF OBJECT_ID(N'dw.ads_sales_overview', N'U') IS NOT NULL DROP TABLE dw.ads_sales_overview;

CREATE TABLE dw.ads_sales_overview (
  stat_date DATE NOT NULL,
  channel NVARCHAR(32) NOT NULL,
  order_cnt BIGINT,
  gmv DECIMAL(18,2),
  CONSTRAINT pk_ads_sales_overview PRIMARY KEY (stat_date, channel)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'管理驾驶舱销售总览', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_sales_overview';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'统计业务日期', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_sales_overview', @level2type=N'COLUMN', @level2name=N'stat_date';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'销售渠道', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_sales_overview', @level2type=N'COLUMN', @level2name=N'channel';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'订单数量', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_sales_overview', @level2type=N'COLUMN', @level2name=N'order_cnt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'成交总额', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_sales_overview', @level2type=N'COLUMN', @level2name=N'gmv';
CREATE UNIQUE INDEX pkidx_ads_sales_overview ON dw.ads_sales_overview (stat_date, channel);
IF OBJECT_ID(N'dw.ads_customer_rank', N'U') IS NOT NULL DROP TABLE dw.ads_customer_rank;

CREATE TABLE dw.ads_customer_rank (
  customer_id BIGINT NOT NULL,
  customer_name NVARCHAR(128) NOT NULL,
  total_amt DECIMAL(18,2),
  rank_no INT,
  CONSTRAINT pk_ads_customer_rank PRIMARY KEY (customer_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户价值排行榜', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_customer_rank';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户唯一标识', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_customer_rank', @level2type=N'COLUMN', @level2name=N'customer_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'客户姓名', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_customer_rank', @level2type=N'COLUMN', @level2name=N'customer_name';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'累计销售金额', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_customer_rank', @level2type=N'COLUMN', @level2name=N'total_amt';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'价值排名', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'ads_customer_rank', @level2type=N'COLUMN', @level2name=N'rank_no';
CREATE UNIQUE INDEX pkidx_ads_customer_rank ON dw.ads_customer_rank (customer_id);

-- ------------------------------------------------------------------
ALTER TABLE dw.dwd_order ADD CONSTRAINT fk_dwd_order_dwd_customer FOREIGN KEY (order_id) REFERENCES dw.dwd_customer (customer_id);
ALTER TABLE dw.dws_customer_sales ADD CONSTRAINT fk_dws_customer_sales_dwd_customer FOREIGN KEY (customer_id) REFERENCES dw.dwd_customer (customer_id);
ALTER TABLE dw.dws_product_sales ADD CONSTRAINT fk_dws_product_sales_dwd_product FOREIGN KEY (product_id) REFERENCES dw.dwd_product (product_id);
ALTER TABLE dw.ads_customer_rank ADD CONSTRAINT fk_ads_customer_rank_dws_customer_sales FOREIGN KEY (customer_id) REFERENCES dw.dws_customer_sales (customer_id);
ALTER TABLE dw.dwd_order ADD CONSTRAINT fk_dwd_order_ods_order FOREIGN KEY (order_id) REFERENCES dw.ods_order (order_id);

-- N:M 桥接表
IF OBJECT_ID(N'dw.dwd_order_dwd_product_rel', N'U') IS NOT NULL DROP TABLE dw.dwd_order_dwd_product_rel;

CREATE TABLE dw.dwd_order_dwd_product_rel (
  dwd_order_id BIGINT NOT NULL,
  dwd_product_id BIGINT NOT NULL,
  CONSTRAINT pk_dwd_order_dwd_product_rel PRIMARY KEY (dwd_order_id, dwd_product_id)
);

EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'N:M 关系桥接表：订单明细 ↔ 商品明细', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order_dwd_product_rel';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'订单明细 主键', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order_dwd_product_rel', @level2type=N'COLUMN', @level2name=N'dwd_order_id';
EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'商品明细 主键', @level0type=N'SCHEMA', @level0name=N'dw', @level1type=N'TABLE', @level1name=N'dwd_order_dwd_product_rel', @level2type=N'COLUMN', @level2name=N'dwd_product_id';
ALTER TABLE dw.dwd_order_dwd_product_rel ADD CONSTRAINT fk_dwd_order_dwd_product_rel_dwd_order FOREIGN KEY (dwd_order_id) REFERENCES dw.dwd_order (order_id);
ALTER TABLE dw.dwd_order_dwd_product_rel ADD CONSTRAINT fk_dwd_order_dwd_product_rel_dwd_product FOREIGN KEY (dwd_product_id) REFERENCES dw.dwd_product (product_id);

-- 脚本结束
