#!/usr/bin/php
<?php
error_reporting(E_RECOVERABLE_ERROR);
error_reporting(E_ALL ^E_NOTICE);
chdir(dirname(__FILE__)); // Sane environment
require('./phplib/getopt.php');
require('./phplib/alarphptemplate-1.0/alarphptemplate.inc.php');
$fname=realpath("./enums.json");
$data=json_decode(@file_get_contents($fname),true);
$allenums=$data['enums'] ?? [];
$defines=$data['defines'] ?? [];
$allflags=$data['flags'] ?? [];
$alllabels=$data['labels'] ?? [];
$program=basename(__FILE__);
// ENUMS LOOP
$loop=array();
ksort($allenums);
foreach ($allenums as $enum=>$enums) {
    $loop[]=genFlagEnum($enum, $enums);

}
$enums_loop=$loop;
// FLAGS LOOP
$loop=array();
ksort($allflags);
foreach ($allflags as $flag=>$flags) {
    $loop[]=genFlagEnum($flag, $flags);
}
$flags_loop=$loop;

//DEFINES LOOP
$loop=[];
foreach ($defines as $desc => $val) {
    $value=$val['value'] ?? '';
    $comment=(string)($val['comment'] ?? '');
    $loop[]=['name'=>$desc,'value'=>$value,'comment'=>trim($comment),'filler'=>str_repeat(' ',45-strlen($desc))];
}
$defines_loop=$loop;
// LABELS LOOP (tabelle etichette en/it: item_types, apply_types, ...)
$labels_loop=genLabels($alllabels,$allenums,$allflags);
$tmpl=new alarTemplate(
	array(
		'flatcache'=>true,
		'stripSpaces'=>true,
	)
);
$source=(string)$fname;
$tmpl->addParam('generator',"$source by $program");
$tmpl->addParam('loop_enums',$enums_loop);
$tmpl->addParam('loop_flags',$flags_loop);
$tmpl->addParam('loop_defines',$defines_loop);
$tmpl->addParam('loop_labels',$labels_loop);
printFile('autoenums.cpp');
printFile('autoenums.hpp');
printFile('autoenums.wiki');
echo "Done\n";
function printFile($name,$dump=false) {
	global $tmpl;
	$tmplname=str_replace('.','_',$name).'.tmpl';
	$tmpl->resetTemplate();
	$tmpl->setFileName($tmplname);
	if ($dump) {
		echo $tmpl->output();
	}
	else {
		file_put_contents($name,$tmpl->output());
	}
	$tmpl->showFinalDebug();
}
function genFlagEnum($enum,$enums) {
    asort($enums,SORT_ASC);
    $item=array();
    $item['key']=$enum;
    $max=0;
    $min=256*256;
    $accept0=null;
    $howmany=0;
    foreach ($enums as $desc=>$value) {
        if (is_string($value)) {
            $item['comment']=trim($value);
        }
        else {
            ++$howmany;
            $comment=(string)($value['comment'] ?? '');
            $value=$value['value'] ?? 0;
            if (is_null($accept0)) {
                if ($value !==0) {
                    list($name,$dummy)=array_pad(explode('_',$desc,2),2,'');
                    $name.="_NONE";
                    //$item['values'][]=array('name'=>$name,'value'=>0,'filler'=>str_repeat(' ',45-strlen($name)),'comment'=>trim($comment));
                    $accept0=false;
                }
                else {
                    $accept0=true;
                }
            }
            $item['values'][]=array('name'=>$desc,'value'=>$value,'filler'=>str_repeat(' ',45-strlen($desc)),'comment'=>trim($comment));
            $max=max($max,$value);
            $min=min($min,$value);
        }
    }
    $item['zero_is_valid']=$accept0;
    $item['max']=$max;
    $item['min']=$min;
    $item['count']=$howmany;
    return $item;
}

/**
 * Tabelle etichette: una voce per valore, con testo inglese ("en") e italiano ("it").
 * Genera le righe C++ (array const char* terminati da "\n", come le vecchie tabelle a mano)
 * e i frammenti per label_tables_json() (JSON servito da myst al portale).
 * Commenti opzionali: "c" (dopo la voce) e "before" (righe di commento prima della voce).
 */
function genLabels($labels,$allenums,$allflags) {
    $loop=[];
    $n=0;
    foreach ($labels as $key=>$tab) {
        $values=$tab['values'] ?? [];
        $en=$tab['en'] ?? $key;
        $it=$tab['it'] ?? ($key.'_ita');
        $kind=$tab['kind'] ?? 'index';
        if (!preg_match('/^[a-z0-9_]+$/',$key) || !in_array($kind,['index','bit'],true)) {
            fwrite(STDERR,"ERROR labels.$key: key must be [a-z0-9_] and kind index|bit\n");
            exit(1);
        }
        // Controllo di coerenza con l'enum collegato (solo avviso, non blocca la generazione)
        if (!empty($tab['enum'])) {
            $e=$allenums[$tab['enum']] ?? ($allflags[$tab['enum']] ?? null);
            if (is_null($e)) {
                fwrite(STDERR,"WARNING labels.$key: enum {$tab['enum']} not found\n");
            }
            else {
                $cnt=0;
                foreach ($e as $v) {
                    if (is_array($v) && ($kind=='index' || ($v['value'] ?? 0)!=0)) {
                        ++$cnt;
                    }
                }
                if ($cnt!=count($values)) {
                    fwrite(STDERR,"WARNING labels.$key: ".count($values)." labels but enum {$tab['enum']} has $cnt values\n");
                }
            }
        }
        $lines_en=[];
        $lines_it=[];
        foreach ($values as $i=>$v) {
            if (!isset($v['en']) || !isset($v['it'])) {
                fwrite(STDERR,"ERROR labels.$key: entry $i needs both en and it\n");
                exit(1);
            }
            // I sorgenti C++ sono latin-1 e il JSON verso il portale deve essere UTF-8 valido: solo ASCII.
            if (preg_match('/[^\x20-\x7e]/',$v['en'].$v['it'])) {
                fwrite(STDERR,"ERROR labels.$key: entry $i has non-ASCII or control characters\n");
                exit(1);
            }
            foreach (($v['before'] ?? []) as $b) {
                $lines_en[]="\t".$b;
            }
            $c=isset($v['c']) ? ' '.$v['c'] : '';
            $lines_en[]="\t\"".addcslashes($v['en'],"\\\"").'",'.$c;
            $lines_it[]="\t\"".addcslashes($v['it'],"\\\"").'",';
        }
        $loop[]=[
            'key'=>$key,
            'en'=>$en,
            'it'=>$it,
            'kind'=>$kind,
            'sep'=>$n>0 ? ',' : '',
            'comment'=>trim($tab['comment'] ?? ''),
            'entries_en'=>implode("\n",$lines_en),
            'entries_it'=>implode("\n",$lines_it),
        ];
        ++$n;
    }
    return $loop;
}
