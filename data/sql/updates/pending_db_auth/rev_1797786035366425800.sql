-- Preserve grants and conflicting definitions; FeatureAccessMgr rejects a mismatched definition.
INSERT INTO `rbac_permissions` (`id`,`name`)
SELECT 100003,'InstanceTools.Reset.Use'
WHERE NOT EXISTS (SELECT 1 FROM `rbac_permissions` WHERE `id`=100003 OR `name`='InstanceTools.Reset.Use');
